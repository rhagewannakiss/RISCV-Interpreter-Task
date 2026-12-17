#include "riscv/cpu.hpp"

#include <bit>
#include <cstdint>

namespace riscv {

Word Cpu::ImmediateOperation(const Instruction& instruction, Word lhs) const {
    const unsigned funct3 = instruction.funct3;
    const unsigned high   = instruction.funct7;
    const unsigned shift  = instruction.rs2;
    const Word immediate  = instruction.Immediate();

    switch (funct3) {
    case 0:
        return lhs + immediate;
    case 2:
        return Signed(lhs) < Signed(immediate);
    case 3:
        return lhs < immediate;
    case 4:
        return lhs ^ immediate;
    case 6:
        return lhs | immediate;
    case 7:
        return lhs & immediate;
    case 1:
        if (high == 0) {
            return lhs << shift;
        }
        if (high == 0x30) {
            switch (shift) {
            case 0:
                return static_cast<Word>(std::countl_zero(lhs));
            case 1:
                return static_cast<Word>(std::countr_zero(lhs));
            case 2:
                return static_cast<Word>(std::popcount(lhs));
            case 4:
                return SignExtend(lhs, 8);
            case 5:
                return SignExtend(lhs, 16);
            default:
                break;
            }
        }
        break;
    case 5:
        if (high == 0) {
            return lhs >> shift;
        }
        if (high == 0x20) {
            return static_cast<Word>(Signed(lhs) >> shift);
        }
        if (high == 0x30) {
            return std::rotr(lhs, static_cast<int>(shift));
        }
        if (immediate == 0x287) {
            Word result = 0;
            for (unsigned byte = 0; byte < 4; byte++) {
                if (((lhs >> (8 * byte)) & 0xff) != 0) {
                    result |= 0xffU << (8 * byte);
                }
            }
            return result;
        }
        if (immediate == 0x698) {
            return (lhs << 24) | ((lhs << 8) & 0x00ff0000) | ((lhs >> 8) & 0x0000ff00) | (lhs >> 24);
        }
        break;
    default:
        break;
    }
    instruction.Illegal();
}

Word Cpu::IntegerOperation(const Instruction& instruction, Word lhs, Word rhs) const {
    const unsigned funct3 = instruction.funct3;
    const unsigned high   = instruction.funct7;
    const unsigned shift  = rhs & 31;

    if (high == 0) {
        switch (funct3) {
        case 0:
            return lhs + rhs;
        case 1:
            return lhs << shift;
        case 2:
            return Signed(lhs) < Signed(rhs);
        case 3:
            return lhs < rhs;
        case 4:
            return lhs ^ rhs;
        case 5:
            return lhs >> shift;
        case 6:
            return lhs | rhs;
        case 7:
            return lhs & rhs;
        }
    }

    if (high == 0x20) {
        switch (funct3) {
        case 0:
            return lhs - rhs;
        case 4:
            return ~(lhs ^ rhs);
        case 5:
            return static_cast<Word>(Signed(lhs) >> shift);
        case 6:
            return lhs | ~rhs;
        case 7:
            return lhs & ~rhs;
        default:
            break;
        }
    }

    if (high == 1) {
        if (rhs == 0 && funct3 >= 4) {
            return funct3 < 6 ? 0xffffffffU : lhs;
        }

        const std::int64_t signed_lhs = Signed(lhs);
        const std::int64_t signed_rhs = Signed(rhs);

        switch (funct3) {
        case 0:
            return lhs * rhs;
        case 1:
            return static_cast<Word>((signed_lhs * signed_rhs) >> 32);
        case 2:
            return static_cast<Word>((signed_lhs * rhs) >> 32);
        case 3:
            return static_cast<Word>((static_cast<std::uint64_t>(lhs) * rhs) >> 32);
        case 4:
            return static_cast<Word>(signed_lhs / signed_rhs);
        case 5:
            return lhs / rhs;
        case 6:
            return static_cast<Word>(signed_lhs % signed_rhs);
        case 7:
            return lhs % rhs;
        }
    }

    if (high == 5) {
        switch (funct3) {
        case 4:
            return Signed(lhs) < Signed(rhs) ? lhs : rhs;
        case 5:
            return lhs < rhs ? lhs : rhs;
        case 6:
            return Signed(lhs) > Signed(rhs) ? lhs : rhs;
        case 7:
            return lhs > rhs ? lhs : rhs;
        default:
            break;
        }
    }

    if (high == 0x30 && funct3 == 1) {
        return std::rotl(lhs, static_cast<int>(shift));
    }

    if (high == 0x30 && funct3 == 5) {
        return std::rotr(lhs, static_cast<int>(shift));
    }

    if (high == 4 && funct3 == 4 && instruction.rs2 == 0) {
        return lhs & 0xffff;
    }
    instruction.Illegal();
}

} // namespace riscv
