#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#include <unistd.h>

#include <gtest/gtest.h>

#include "riscv/bits.hpp"

namespace {

using riscv::Word;
constexpr Word base = 0x10000;

Word R(Word high, Word rs2, Word rs1, Word operation, Word rd, Word opcode = 0x33) {
    return high << 25 | rs2 << 20 | rs1 << 15 | operation << 12 | rd << 7 | opcode;
}

Word I(Word immediate, Word rs1, Word operation, Word rd, Word opcode = 0x13) {
    return immediate << 20 | rs1 << 15 | operation << 12 | rd << 7 | opcode;
}

Word S(Word offset, Word rs2, Word rs1, Word operation, Word opcode = 0x23) {
    return R((offset >> 5) & 0x7f, rs2, rs1, operation, offset & 31, opcode);
}

Word B(Word offset, Word rs2, Word rs1, Word operation) {
    return (offset & 0x1000) << 19 | (offset & 0x7e0) << 20 | rs2 << 20 | rs1 << 15 | operation << 12 |
           (offset & 0x1e) << 7 | (offset & 0x800) >> 4 | 0x63;
}

Word J(Word offset, Word rd) {
    return (offset & 0x100000) << 11 | (offset & 0x7fe) << 20 | (offset & 0x800) << 9 | (offset & 0xff000) |
           rd << 7 | 0x6f;
}

void Put(std::string& data, size_t offset, Word value, unsigned size = 4) {
    for (unsigned i = 0; i < size; i++) {
        data.at(offset + i) = static_cast<char>(value >> (8 * i));
    }
}

std::string Elf(const std::vector<Word>& words) {
    const Word size = static_cast<Word>(words.size()) * 4;
    std::string data(0x100 + size, '\0');
    data.replace(0, 7, "\177ELF\1\1\1");
    Put(data, 16, 2, 2);
    Put(data, 18, 243, 2);
    Put(data, 20, 1);
    Put(data, 24, base);
    Put(data, 28, 52);
    Put(data, 40, 52, 2);
    Put(data, 42, 32, 2);
    Put(data, 44, 1, 2);

    Put(data, 52, 1);
    Put(data, 56, 0x100);
    Put(data, 60, base);
    Put(data, 64, base);
    Put(data, 68, size);
    Put(data, 72, size + 4096);
    Put(data, 76, 7);
    Put(data, 80, 0x100);

    for (size_t i = 0; i < words.size(); i++) {
        Put(data, 0x100 + 4 * i, words[i]);
    }
    return data;
}

bool WriteFile(const char* path, const std::string& data) {
    std::FILE* file = std::fopen(path, "wb");
    if (!file) {
        return false;
    }

    size_t written = std::fwrite(data.data(), 1, data.size(), file);
    int status     = std::fclose(file);
    return written == data.size() && status == 0;
}

class InterpreterTest : public testing::Test {
  protected:
    void SetUp() override {
        std::string pattern = testing::TempDir() + "riscv-XXXXXX";
        ASSERT_NE(mkdtemp(pattern.data()), nullptr);
        directory_ = pattern;
    }

    void TearDown() override {
        if (!directory_.empty()) {
            std::filesystem::remove_all(directory_);
        }
    }

    template <typename... Args>
    void RunElf(const std::string& data, int status, const char* message, Args... args) {
        const std::string path = directory_ + "/test.elf";
        ASSERT_TRUE(WriteFile(path.c_str(), data));
        if (!input_.empty()) {
            ASSERT_TRUE(WriteFile((directory_ + "/input").c_str(), input_));
        }

        EXPECT_EXIT(
            {
                if (!input_.empty()) {
                    if (!std::freopen((directory_ + "/input").c_str(), "rb", stdin) ||
                        !std::freopen((directory_ + "/output").c_str(), "wb", stdout)) {
                        _exit(126);
                    }
                }
                execl(INTERPRETER_PATH, INTERPRETER_PATH, path.c_str(), args..., static_cast<char*>(nullptr));
                _exit(127);
            },
            testing::ExitedWithCode(status), message);
    }

    void Emit(Word instruction) {
        words_.push_back(instruction);
    }

    void Li(Word rd, Word value) {
        Emit(((value + 0x800) & 0xfffff000) | rd << 7 | 0x37);
        Emit(I(value, rd, 0, rd));
    }

    void Exit(Word status = 0) {
        Emit(I(status, 0, 0, 10));
        Emit(I(93, 0, 0, 17));
        Emit(0x73);
    }

    void Check(Word reg, Word expected) {
        Li(31, expected);
        Emit(B(16, 31, reg, 0));
        Exit(++checks_);
    }

    void Float(Word reg, Word bits) {
        Li(28, bits);
        Emit(R(0x78, 0, 28, 0, reg, 0x53));
    }

    void CheckFloat(Word reg, Word expected) {
        Emit(R(0x70, 0, reg, 0, 29, 0x53));
        Check(29, expected);
    }

    void ClearFlags() {
        Emit(I(1, 0, 5, 0, 0x73));
    }

    void CheckFlags(Word expected) {
        Emit(I(1, 0, 2, 29, 0x73));
        Check(29, expected);
    }

    void CheckProgram() {
        Exit();
        RunElf(Elf(words_), 0, "^$");
    }

    void Binary(Word high, Word op, Word lhs, Word rhs, Word expected) {
        Li(5, lhs);
        Li(6, rhs);
        Emit(R(high, 6, 5, op, 5));
        Check(5, expected);
    }

    void Immediate(Word value, Word op, Word lhs, Word expected) {
        Li(5, lhs);
        Emit(I(value, 5, op, 6));
        Check(6, expected);
    }

    std::string directory_;
    std::string input_;
    std::vector<Word> words_;
    Word checks_ = 0;
};

TEST_F(InterpreterTest, IntegerArithmetic) {
    Li(0, 123);
    Check(0, 0);
    Binary(0, 0, 0xFFFFFFFF, 2, 1);
    Binary(0x20, 0, 0, 1, 0xFFFFFFFF);
    Binary(0, 1, 0x80000001, 33, 2);
    Binary(0, 5, 0x80000000, 33, 0x40000000);
    Binary(0x20, 5, 0x80000000, 63, 0xFFFFFFFF);
    Binary(0, 2, 0xFFFFFFFF, 1, 1);
    Binary(0, 3, 0xFFFFFFFF, 1, 0);
    Binary(0, 4, 0xABCD, 0x1234, 0xB9F9);
    Binary(0, 6, 0xABCD, 0x1234, 0xBBFD);
    Binary(0, 7, 0xABCD, 0x1234, 0x0204);

    Immediate(-2048U, 0, 2047, 0xFFFFFFFF);
    Immediate(-1U, 2, 0, 0);
    Immediate(-1U, 3, 0, 1);
    Immediate(-1U, 4, 0xAABBCCDD, 0x55443322);
    Immediate(-1U, 6, 0, 0xFFFFFFFF);
    Immediate(-1U, 7, 0xAABBCCDD, 0xAABBCCDD);
    Immediate(31, 1, 1, 0x80000000);
    Immediate(31, 5, 0x80000000, 1);
    Immediate(0x41F, 5, 0x80000000, 0xFFFFFFFF);
    CheckProgram();
}

TEST_F(InterpreterTest, MultiplyDivide) {
    Binary(1, 0, -2U, 3, -6U);
    Binary(1, 1, -2U, 3, -1U);
    Binary(1, 2, -2U, 0xFFFFFFFF, -2U);
    Binary(1, 3, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFE);
    Binary(1, 4, -7U, 3, -2U);
    Binary(1, 5, 0xFFFFFFFE, 2, 0x7FFFFFFF);
    Binary(1, 6, -7U, 3, -1U);
    Binary(1, 7, 0xFFFFFFFE, 3, 2);
    Binary(1, 4, 0x80000000, -1U, 0x80000000);
    Binary(1, 6, 0x80000000, -1U, 0);
    Binary(1, 4, 7, 0, -1U);
    Binary(1, 5, 7, 0, -1U);
    Binary(1, 6, 7, 0, 7);
    Binary(1, 7, 7, 0, 7);
    CheckProgram();
}

TEST_F(InterpreterTest, Zbb) {
    Binary(0x20, 4, 0xFF00, 0x0F0F, 0xFFFF0FF0);
    Binary(0x20, 6, 0xFF00, 0x0F0F, 0xFFFFFFF0);
    Binary(0x20, 7, 0xFF00, 0x0F0F, 0xF000);
    Binary(5, 4, -1U, 1, -1U);
    Binary(5, 5, -1U, 1, 1);
    Binary(5, 6, -1U, 1, 1);
    Binary(5, 7, -1U, 1, -1U);
    Binary(0x30, 1, 0x80000001, 1, 3);
    Binary(0x30, 5, 0x80000001, 1, 0xC0000000);
    Binary(0x30, 5, 0x12345678, 32, 0x12345678);

    Immediate(0x600, 1, 0, 32);
    Immediate(0x600, 1, 1, 31);
    Immediate(0x601, 1, 0, 32);
    Immediate(0x601, 1, 0x80, 7);
    Immediate(0x602, 1, 0xF0FF00, 12);
    Immediate(0x604, 1, 0x80, 0xFFFFFF80);
    Immediate(0x605, 1, 0x8000, 0xFFFF8000);
    Immediate(0x608, 5, 0x12345678, 0x78123456);
    Immediate(0x287, 5, 0x01000080, 0xFF0000FF);
    Immediate(0x698, 5, 0x12345678, 0x78563412);
    Li(5, 0x1234ABCD);
    Emit(R(4, 0, 5, 4, 6));
    Check(6, 0xABCD);
    CheckProgram();
}

TEST_F(InterpreterTest, MemoryStackAndArguments) {
    Emit(I(15, 2, 7, 5));
    Check(5, 0);
    Emit(I(0, 2, 2, 5, 3));
    Check(5, 3);
    Emit(I(8, 2, 2, 5, 3));
    Emit(I(0, 5, 4, 6, 3));
    Check(6, 'a');
    Emit(I(12, 2, 2, 5, 3));
    Emit(I(0, 5, 4, 6, 3));
    Check(6, 0);
    for (Word offset : {16U, 20U, 24U, 28U}) {
        Emit(I(offset, 2, 2, 6, 3));
        Check(6, 0);
    }

    Emit(I(-32U, 2, 0, 2));
    Li(5, 0x80FFFE81);
    Emit(S(1, 5, 2, 2));
    const Word loads[][3] = {
        {1, 0, -127U}, {1, 4, 129}, {3, 1, -32513U}, {3, 5, 0x80FF}, {1, 2, 0x80FFFE81},
    };
    for (const auto& [offset, op, expected] : loads) {
        Emit(I(offset, 2, op, 6, 3));
        Check(6, expected);
    }
    Li(5, 0x12345678);
    Emit(S(8, 5, 2, 0));
    Emit(S(9, 5, 2, 1));
    Emit(I(8, 2, 2, 6, 3));
    Check(6, 0x00567878);
    Float(1, 0x7FA12345);
    Emit(S(12, 1, 2, 2, 0x27));
    Emit(I(12, 2, 2, 2, 0x07));
    CheckFloat(2, 0x7FA12345);
    Exit();
    RunElf(Elf(words_), 0, "^$", "abc", "");
}

TEST_F(InterpreterTest, ControlFlow) {
    Emit(5 << 7 | 0x17);
    Check(5, base);
    Li(5, 3);
    Emit(I(-1U, 5, 0, 5));
    Emit(B(-4U, 0, 5, 1));
    Check(5, 0);

    const Word branches[][3] = {
        {0, 4, 4}, {1, 4, 5}, {4, -1U, 0}, {5, 0, -1U}, {6, 0, -1U}, {7, -1U, 0},
    };
    for (const auto& [op, lhs, rhs] : branches) {
        Li(5, lhs);
        Li(6, rhs);
        Emit(B(16, 6, 5, op));
        Exit(99);
    }

    const Word link = base + static_cast<Word>(words_.size()) * 4 + 4;
    Emit(J(16, 5));
    Exit(98);
    Check(5, link);
    const Word target = base + static_cast<Word>(words_.size()) * 4 + 12;
    Li(5, target | 1);
    Emit(I(0, 5, 0, 5, 0x67));
    Check(5, target);
    CheckProgram();
}

TEST_F(InterpreterTest, Syscalls) {
    Emit(I(-64U, 2, 0, 2));
    Li(10, 0);
    Emit(I(0, 2, 0, 11));
    Li(12, 64);
    Li(17, 63);
    Emit(0x73);
    Check(10, 7);
    Emit(I(0, 10, 0, 12));
    Li(10, 1);
    Li(17, 64);
    Emit(0x73);
    Check(10, 7);

    const Word calls[][5] = {
        {64, 8, 0, 1, -9U},
        {64, 1, 0, 1, -14U},
        {64, 1, 0, 0, 0},
        {999, 0, 0, 0, -38U},
    };
    for (const auto& [number, fd, address, count, expected] : calls) {
        Li(10, fd);
        Li(11, address);
        Li(12, count);
        Li(17, number);
        Emit(0x73);
        Check(10, expected);
    }

    const char input[] = "a\0b\xff\n12";
    input_.assign(input, sizeof(input) - 1);
    CheckProgram();

    std::FILE* output = std::fopen((directory_ + "/output").c_str(), "rb");
    ASSERT_NE(output, nullptr);
    char data[sizeof(input)];
    size_t count = std::fread(data, 1, sizeof(data), output);
    EXPECT_EQ(std::ferror(output), 0);
    EXPECT_EQ(std::fclose(output), 0);
    EXPECT_EQ(std::string(data, count), input_);
}

TEST_F(InterpreterTest, ExitStatus) {
    Exit(511);
    RunElf(Elf(words_), 255, "^$");
}

TEST_F(InterpreterTest, CsrOperations) {
    Li(5, 0x155);
    Emit(I(3, 5, 1, 5, 0x73));
    Check(5, 0);
    CheckFlags(0x15);
    Emit(I(2, 0, 2, 6, 0x73));
    Check(6, 2);

    Li(5, 0x0A);
    Emit(I(1, 5, 2, 6, 0x73));
    Check(6, 0x15);
    Emit(I(1, 5, 3, 6, 0x73));
    Check(6, 0x1F);
    Emit(I(2, 1, 5, 6, 0x73));
    Check(6, 2);
    Emit(I(2, 2, 6, 6, 0x73));
    Check(6, 1);
    Emit(I(2, 1, 7, 6, 0x73));
    Check(6, 3);
    Emit(I(3, 0, 2, 6, 0x73));
    Check(6, 0x55);
    CheckProgram();
}

TEST_F(InterpreterTest, ReadOnlyCounters) {
    Emit(I(0xC00, 0, 2, 5, 0x73));
    Emit(I(0xC01, 0, 3, 6, 0x73));
    Emit(I(0xC02, 0, 6, 7, 0x73));
    Emit(I(0xC82, 0, 7, 8, 0x73));
    Check(5, 0);
    Check(6, 1);
    Check(7, 2);
    Check(8, 0);
    CheckProgram();

    for (Word op : {1U, 2U, 3U, 5U, 6U, 7U}) {
        SCOPED_TRACE(op);
        RunElf(Elf({I(0xC00, 5, op, 0, 0x73)}), 1, "Unsupported instruction");
    }
}

TEST_F(InterpreterTest, FusedSigns) {
    Float(1, 0x40000000);
    Float(2, 0x40400000);
    Float(31, 0x3F800000);
    const Word cases[][2] = {
        {0x43, 0x40E00000},
        {0x47, 0x40A00000},
        {0x4B, 0xC0A00000},
        {0x4F, 0xC0E00000},
    };
    for (const auto& [opcode, expected] : cases) {
        Emit(31U << 27 | R(0, 2, 1, 0, 3, opcode));
        CheckFloat(3, expected);
    }
    CheckProgram();
}

TEST_F(InterpreterTest, FloatArithmeticRoundingAndFlags) {
    const Word cases[][6] = {
        {0, 0x3F800000, 0x33800000, 0, 0x3F800000, 1},
        {0, 0x3F800000, 0x33800000, 4, 0x3F800001, 1},
        {0, 0xBF800000, 0xB3800000, 4, 0xBF800001, 1},
        {0, 0x3F800000, 0x33800000, 3, 0x3F800001, 1},
        {0, 0xBF800000, 0xB3800000, 2, 0xBF800001, 1},
        {4, 0x40000000, 0x3F800000, 0, 0x3F800000, 0},
        {8, 0x40000000, 0x40400000, 0, 0x40C00000, 0},
        {8, 1, 0x3F000000, 0, 0, 3},
        {8, 1, 0x3F000000, 4, 1, 3},
        {8, 0x7F7FFFFF, 0x40000000, 0, 0x7F800000, 5},
        {8, 0x7F7FFFFF, 0x40000000, 1, 0x7F7FFFFF, 5},
        {12, 0x3F800000, 0, 0, 0x7F800000, 8},
        {12, 0, 0, 0, 0x7FC00000, 16},
        {0, 0x7FA12345, 0x3F800000, 0, 0x7FC00000, 16},
        {0, 0x7FC12345, 0x3F800000, 0, 0x7FC00000, 0},
    };
    for (const auto& [high, lhs, rhs, rounding, expected, flags] : cases) {
        Float(1, lhs);
        Float(2, rhs);
        ClearFlags();
        Emit(R(high, 2, 1, rounding, 3, 0x53));
        CheckFloat(3, expected);
        CheckFlags(flags);
    }

    Float(1, 0x40800000);
    Emit(R(0x2C, 0, 1, 0, 3, 0x53));
    CheckFloat(3, 0x40000000);

    Float(1, 0x3F800001);
    Float(2, 0x3F7FFFFE);
    Float(3, 0xBF800000);
    Emit(3U << 27 | R(0, 2, 1, 0, 4, 0x43));
    CheckFloat(4, 0xA8800000); // Separate multiply and add would give zero.

    Float(1, 0x3F800000);
    Float(2, 0x33800000);
    Emit(I(2, 3, 5, 0, 0x73));
    Emit(R(0, 2, 1, 7, 3, 0x53));
    CheckFloat(3, 0x3F800001);
    CheckProgram();
}

TEST_F(InterpreterTest, FloatConversion) {
    const Word to_integer[][5] = {
        {0x3FC00000, 0, 0, 2, 1},           {0x3FC00000, 0, 1, 1, 1},           {0xBFC00000, 0, 4, -2U, 1},
        {0x7FC00000, 0, 0, 0x7FFFFFFF, 16}, {0x7F800000, 1, 0, 0xFFFFFFFF, 16}, {0xBF800000, 1, 0, 0, 16},
        {0xCF000000, 0, 0, 0x80000000, 0},  {0xBE800000, 1, 1, 0, 1},
    };
    for (const auto& [value, is_unsigned, rounding, expected, flags] : to_integer) {
        Float(1, value);
        ClearFlags();
        Emit(R(0x60, is_unsigned, 1, rounding, 5, 0x53));
        Check(5, expected);
        CheckFlags(flags);
    }

    const Word to_float[][4] = {
        {16777217, 0, 0, 0x4B800000},
        {16777217, 0, 4, 0x4B800001},
        {-1U, 0, 0, 0xBF800000},
        {0xFFFFFFFF, 1, 1, 0x4F7FFFFF},
    };
    for (const auto& [value, is_unsigned, rounding, expected] : to_float) {
        Li(5, value);
        Emit(R(0x68, is_unsigned, 5, rounding, 3, 0x53));
        CheckFloat(3, expected);
    }
    CheckProgram();
}

TEST_F(InterpreterTest, FloatComparisonAndClassification) {
    const Word classes[][2] = {
        {0xFF800000, 1}, {0xBF800000, 2},  {0x80000001, 4},   {0x80000000, 8},   {0, 16},
        {1, 32},         {0x3F800000, 64}, {0x7F800000, 128}, {0x7FA00000, 256}, {0x7FC00000, 512},
    };
    for (const auto& [bits, classification] : classes) {
        Float(1, bits);
        ClearFlags();
        Emit(R(0x70, 0, 1, 1, 5, 0x53));
        Check(5, classification);
        CheckFlags(0);
    }

    Float(1, 0);
    Float(2, 0x80000000);
    Emit(R(0x14, 2, 1, 0, 3, 0x53));
    CheckFloat(3, 0x80000000);
    Emit(R(0x14, 2, 1, 1, 3, 0x53));
    CheckFloat(3, 0);

    Float(1, 0x7FC12345);
    for (Word op : {2U, 1U, 0U}) {
        ClearFlags();
        Emit(R(0x50, 2, 1, op, 5, 0x53));
        Check(5, 0);
        CheckFlags(op == 2 ? 0 : 16);
    }
    Emit(R(0x10, 2, 1, 0, 3, 0x53));
    CheckFloat(3, 0xFFC12345);
    CheckProgram();
}

TEST_F(InterpreterTest, RejectInvalidElf) {
    Exit();
    const std::string valid = Elf(words_);
    RunElf(valid.substr(0, 30), 1, "Invalid ELF file size");
    RunElf(std::string(valid.size(), '\0'), 1, "Expected a little-endian");

    const Word cases[][3] = {
        {4, 1, 2},           // ELF64
        {5, 1, 2},           // big endian
        {18, 2, 62},         // wrong machine
        {16, 2, 3},          // dynamic
        {36, 4, 1},          // compressed
        {24, 4, 0},          // bad entry
        {24, 4, base + 2},   // misaligned entry
        {28, 4, 0xFFFFFFFF}, // bad headers
        {68, 4, 0xFFFFFFFF}, // bad segment
        {72, 4, 0xFFFFFFFF}, // too much memory
        {32, 4, 0xFFFFFFFF}, // bad sections
        {80, 4, 3},          // bad alignment
    };
    for (const auto& [offset, size, value] : cases) {
        SCOPED_TRACE(offset);
        std::string damaged = valid;
        Put(damaged, offset, value, size);
        RunElf(damaged, 1, ".+");
    }
}

TEST_F(InterpreterTest, GuestFaults) {
    const Word faults[] = {
        0xFFFFFFFF, I(0, 0, 2, 0, 3),      0x00100073, I(0xC00, 1, 1, 0, 0x73), R(2, 0, 0, 0, 0),
        J(2, 0),    R(0, 0, 0, 5, 0, 0x53)};
    for (Word instruction : faults) {
        SCOPED_TRACE(instruction);
        RunElf(Elf({instruction}), 1, "pc=0x10000");
    }
}

} // namespace
