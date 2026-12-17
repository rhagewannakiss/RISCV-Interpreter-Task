#include "riscv/cpu.hpp"

#include <bit>
#include <cfenv>
#include <cmath>
#include <limits>
#include <stdexcept>

#include "riscv/bits.hpp"

namespace riscv {

namespace {

static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);
static_assert(std::numeric_limits<long double>::digits >= 53);

constexpr Word sign_bit      = 0x80000000;
constexpr Word canonical_nan = 0x7fc00000;

enum FloatFlag : Word {
    Inexact      = 1U << 0,
    Underflow    = 1U << 1,
    Overflow     = 1U << 2,
    DivideByZero = 1U << 3,
    Invalid      = 1U << 4
};

bool IsNan(Word value) {
    return (value & 0x7fffffff) > 0x7f800000;
}

bool IsSignalingNan(Word value) {
    return IsNan(value) && (value & 0x00400000) == 0;
}

class FloatEnvironment {
  public:
    explicit FloatEnvironment(unsigned rounding) {
        std::feholdexcept(&saved_);
        constexpr int modes[] = {FE_TONEAREST, FE_TOWARDZERO, FE_DOWNWARD, FE_UPWARD, FE_TONEAREST};
        std::fesetround(modes[rounding]);
    }

    ~FloatEnvironment() {
        std::fesetenv(&saved_);
    }

    Word Flags() const {
        const int flags = std::fetestexcept(FE_ALL_EXCEPT);
        Word result     = 0;
        if (flags & FE_INEXACT) {
            result |= Inexact;
        }
        if (flags & FE_UNDERFLOW) {
            result |= Underflow;
        }
        if (flags & FE_OVERFLOW) {
            result |= Overflow;
        }
        if (flags & FE_DIVBYZERO) {
            result |= DivideByZero;
        }
        if (flags & FE_INVALID) {
            result |= Invalid;
        }
        return result;
    }

  private:
    std::fenv_t saved_{};
};

enum class Operation {
    Add,
    Subtract,
    Multiply,
    Divide,
    Sqrt,
    Fused,
    Convert
};

float RoundTiesAway(float result, Operation operation, long double lhs, long double rhs, long double third) {
    if (!std::isfinite(result)) {
        return result;
    }

    const float infinity = std::numeric_limits<float>::infinity();
    const float away     = std::nextafter(result, std::copysign(infinity, result));
    if (!std::isfinite(away)) {
        return result;
    }

    const long double midpoint = (static_cast<long double>(result) + away) / 2;

    bool tie = false;
    switch (operation) {
    case Operation::Add:
        tie = lhs + rhs == midpoint;
        break;
    case Operation::Subtract:
        tie = lhs - rhs == midpoint;
        break;
    case Operation::Multiply:
        tie = lhs * rhs == midpoint;
        break;
    case Operation::Divide:
        tie = rhs != 0 && lhs == midpoint * rhs;
        break;
    case Operation::Sqrt:
        tie = lhs == midpoint * midpoint;
        break;
    case Operation::Convert:
        tie = lhs == midpoint;
        break;
    case Operation::Fused: {
        const long double product = lhs * rhs;
        // Subtract first to preserve a tiny addend.
        if (std::fabs(product) >= std::fabs(third)) {
            tie = product - midpoint == -third;
        } else {
            tie = third - midpoint == -product;
        }
        break;
    }
    }
    return tie ? away : result;
}

Word Classify(Word bits) {
    const bool negative = (bits & sign_bit) != 0;
    const Word exponent = (bits >> 23) & 0xff;
    const Word fraction = bits & 0x7fffff;

    if (exponent == 0xff) {
        if (fraction == 0) {
            return 1U << (negative ? 0 : 7);
        }
        return 1U << (IsSignalingNan(bits) ? 8 : 9);
    }
    if (exponent == 0) {
        if (fraction == 0) {
            return 1U << (negative ? 3 : 4);
        }
        return 1U << (negative ? 2 : 5);
    }
    return 1U << (negative ? 1 : 6);
}

} // namespace

Word Cpu::FloatMinMax(Word lhs, Word rhs, bool maximum) {
    if (IsSignalingNan(lhs) || IsSignalingNan(rhs)) {
        fcsr_ |= Invalid;
    }
    if (IsNan(lhs) && IsNan(rhs)) {
        return canonical_nan;
    }
    if (IsNan(lhs)) {
        return rhs;
    }
    if (IsNan(rhs)) {
        return lhs;
    }

    const float first  = std::bit_cast<float>(lhs);
    const float second = std::bit_cast<float>(rhs);

    if (first == 0 && second == 0) {
        return maximum ? lhs & rhs : lhs | rhs;
    }
    if (maximum) {
        return first > second ? lhs : rhs;
    }
    return first < second ? lhs : rhs;
}

Word Cpu::CompareFloats(Word lhs, Word rhs, unsigned operation) {
    if (IsNan(lhs) || IsNan(rhs)) {
        if (operation != 2 || IsSignalingNan(lhs) || IsSignalingNan(rhs)) {
            fcsr_ |= Invalid;
        }
        return 0;
    }

    const float first  = std::bit_cast<float>(lhs);
    const float second = std::bit_cast<float>(rhs);

    if (operation == 0) {
        return first <= second;
    }
    if (operation == 1) {
        return first < second;
    }
    return first == second;
}

Word Cpu::FloatToInteger(Word bits, bool is_unsigned, unsigned rounding) {
    const long double value   = std::bit_cast<float>(bits);
    const long double rounded = rounding == 4 ? std::round(value) : std::nearbyint(value);
    const long double minimum = is_unsigned ? 0.0L : -2147483648.0L;
    const long double maximum = is_unsigned ? 4294967295.0L : 2147483647.0L;

    if (IsNan(bits) || rounded > maximum) {
        fcsr_ |= Invalid;
        return is_unsigned ? 0xffffffff : 0x7fffffff;
    }
    if (rounded < minimum) {
        fcsr_ |= Invalid;
        return is_unsigned ? 0 : 0x80000000;
    }
    if (rounded != value) {
        fcsr_ |= Inexact;
    }
    return static_cast<Word>(static_cast<std::int64_t>(rounded));
}

void Cpu::ExecuteFloat(const Instruction& instruction) {
    if (instruction.opcode != Opcode::OpFloat) {
        FloatArithmetic(instruction);
        return;
    }

    const Word lhs        = floats_[instruction.rs1];
    const Word rhs        = floats_[instruction.rs2];
    const unsigned rd     = instruction.rd;
    const unsigned funct3 = instruction.funct3;

    switch (instruction.funct7) {
    case 0x10: {
        Word sign = rhs;
        if (funct3 == 1) {
            sign = ~rhs;
        } else if (funct3 == 2) {
            sign = lhs ^ rhs;
        } else if (funct3 != 0) {
            instruction.Illegal();
        }
        floats_[rd] = (lhs & ~sign_bit) | (sign & sign_bit);
        break;
    }
    case 0x14:
        if (funct3 > 1) {
            instruction.Illegal();
        }
        floats_[rd] = FloatMinMax(lhs, rhs, funct3 == 1);
        break;
    case 0x50:
        if (funct3 > 2) {
            instruction.Illegal();
        }
        SetRegister(rd, CompareFloats(lhs, rhs, funct3));
        break;
    case 0x70:
        if (instruction.rs2 != 0 || funct3 > 1) {
            instruction.Illegal();
        }
        SetRegister(rd, funct3 == 0 ? lhs : Classify(lhs));
        break;
    case 0x78:
        if (instruction.rs2 != 0 || funct3 != 0) {
            instruction.Illegal();
        }
        floats_[rd] = registers_[instruction.rs1];
        break;
    default:
        FloatArithmetic(instruction);
    }
}

void Cpu::FloatArithmetic(const Instruction& instruction) {
    const Opcode opcode = instruction.opcode;
    const unsigned rs1  = instruction.rs1;
    const unsigned rs2  = instruction.rs2;

    unsigned rounding = instruction.funct3;
    if (rounding == 7) {
        rounding = (fcsr_ >> 5) & 7;
    }
    if (rounding > 4) {
        throw std::runtime_error("Invalid floating-point rounding mode");
    }

    const FloatEnvironment environment(rounding);
    if (opcode == Opcode::OpFloat && instruction.funct7 == 0x60) {
        if (rs2 > 1) {
            instruction.Illegal();
        }
        SetRegister(instruction.rd, FloatToInteger(floats_[rs1], rs2 == 1, rounding));
        return;
    }

    const float lhs = std::bit_cast<float>(floats_[rs1]);
    const float rhs = std::bit_cast<float>(floats_[rs2]);

    Operation operation   = Operation::Add;
    volatile float first  = lhs;
    volatile float second = rhs;
    volatile float result = 0;

    long double exact_lhs   = 0;
    long double exact_rhs   = 0;
    long double exact_third = 0;

    Word flags = 0;
    // Read flags before widening signaling NaNs.
    if (opcode != Opcode::OpFloat) {
        if (instruction.FloatFormat() != 0) {
            instruction.Illegal();
        }
        float product_lhs = lhs;
        float addend      = std::bit_cast<float>(floats_[instruction.Rs3()]);
        if (opcode == Opcode::Fnmsub || opcode == Opcode::Fnmadd) {
            product_lhs = -product_lhs;
        }
        if (opcode == Opcode::Fmsub || opcode == Opcode::Fnmadd) {
            addend = -addend;
        }

        result = std::fma(product_lhs, rhs, addend);
        flags  = environment.Flags();

        exact_lhs   = product_lhs;
        exact_rhs   = rhs;
        exact_third = addend;
        operation   = Operation::Fused;

        if ((std::isinf(lhs) && rhs == 0) || (lhs == 0 && std::isinf(rhs))) {
            flags |= Invalid;
        }
    } else {
        switch (instruction.funct7) {
        case 0x00:
            operation = Operation::Add;
            result    = first + second;
            break;
        case 0x04:
            operation = Operation::Subtract;
            result    = first - second;
            break;
        case 0x08:
            operation = Operation::Multiply;
            result    = first * second;
            break;
        case 0x0c:
            operation = Operation::Divide;
            result    = first / second;
            break;
        case 0x2c:
            if (rs2 != 0) {
                instruction.Illegal();
            }
            operation = Operation::Sqrt;
            result    = std::sqrt(first);
            break;
        case 0x68:
            if (rs2 > 1) {
                instruction.Illegal();
            }
            operation = Operation::Convert;
            if (rs2 == 0) {
                volatile std::int32_t value = Signed(registers_[rs1]);

                result    = static_cast<float>(value);
                exact_lhs = value;
            } else {
                volatile Word value = registers_[rs1];

                result    = static_cast<float>(value);
                exact_lhs = value;
            }
            break;
        default:
            instruction.Illegal();
        }
        flags = environment.Flags();
    }

    if (operation != Operation::Convert && operation != Operation::Fused) {
        exact_lhs = lhs;
        exact_rhs = rhs;
    }
    float rounded = result;
    if (rounding == 4) {
        rounded = RoundTiesAway(rounded, operation, exact_lhs, exact_rhs, exact_third);
    }

    Word bits = std::bit_cast<Word>(rounded);
    if (IsNan(bits)) {
        bits = canonical_nan;
    }

    // RISC-V detects tininess after rounding.
    if ((bits & 0x7f800000) != 0) {
        flags &= ~Underflow;
    }
    fcsr_ |= flags;
    floats_[instruction.rd] = bits;
}

} // namespace riscv
