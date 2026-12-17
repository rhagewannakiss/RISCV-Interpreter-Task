#include <stdexcept>

#include <gtest/gtest.h>

#include "riscv/bits.hpp"
#include "riscv/instruction.hpp"
#include "riscv/memory.hpp"

namespace {

class MemoryTest : public testing::Test {
  protected:
    void SetUp() override {
        const riscv::Byte data[] = {0x13, 0x05, 0xf0, 0xff};
        memory_.Map(0x1000, 8, riscv::Memory::Read | riscv::Memory::Execute, data);
        memory_.Map(0x1008, 8, riscv::Memory::Read | riscv::Memory::Write);
    }

    riscv::Memory memory_;
};

TEST_F(MemoryTest, InitialDataAndZeroFill) {
    EXPECT_EQ(memory_.Load(0x1000, 4, riscv::Memory::Execute), 0xfff00513U);
    EXPECT_EQ(memory_.Load(0x1004, 4), 0U);
    EXPECT_EQ(memory_.Load(0x1008, 4), 0U);
}

TEST_F(MemoryTest, UnalignedStore) {
    memory_.Store(0x1009, 4, 0x12345678);
    EXPECT_EQ(memory_.Load(0x1008, 2), 0x7800U);
    EXPECT_EQ(memory_.Load(0x100a, 2), 0x3456U);
    EXPECT_EQ(memory_.Load(0x100c, 2), 0x0012U);
}

TEST_F(MemoryTest, Permissions) {
    EXPECT_THROW(memory_.Store(0x1000, 4, 0), std::runtime_error);
    EXPECT_THROW(memory_.Load(0x1008, 4, riscv::Memory::Execute), std::runtime_error);
    EXPECT_EQ(memory_.Load(0x1000, 4), 0xfff00513U);
}

TEST_F(MemoryTest, InvalidAccessWidth) {
    memory_.Store(0x1008, 4, 0x12345678);
    for (unsigned size : {0U, 3U, 5U, 8U}) {
        EXPECT_THROW(memory_.Load(0x1008, size), std::runtime_error);
        EXPECT_THROW(memory_.Store(0x1008, size, 0), std::runtime_error);
    }
    EXPECT_EQ(memory_.Load(0x1008, 4), 0x12345678U);
    EXPECT_EQ(memory_.Access(0x1008, 8, riscv::Memory::Read).size(), 8U);
}

TEST_F(MemoryTest, RegionBounds) {
    EXPECT_THROW(memory_.Load(0x0fff, 2), std::runtime_error);
    EXPECT_THROW(memory_.Load(0x1007, 2), std::runtime_error);
    EXPECT_THROW(memory_.Store(0x100f, 2, 1), std::runtime_error);
    EXPECT_THROW(memory_.Map(0x0fff, 2, riscv::Memory::Read), std::runtime_error);
    EXPECT_THROW(memory_.Map(0x1007, 2, riscv::Memory::Read), std::runtime_error);
}

TEST_F(MemoryTest, AddressLimit) {
    EXPECT_THROW(memory_.Map(0xfffffffc, 5, riscv::Memory::Read), std::runtime_error);
    memory_.Map(0xfffffffc, 4, riscv::Memory::Read | riscv::Memory::Write);
    memory_.Store(0xffffffff, 1, 0x42);
    EXPECT_EQ(memory_.Load(0xffffffff, 1), 0x42U);
    EXPECT_THROW(memory_.Load(0xffffffff, 2), std::runtime_error);
}

TEST(InstructionTest, SignExtension) {
    EXPECT_EQ(riscv::SignExtend(0x12345680, 8), 0xffffff80U);
    EXPECT_EQ(riscv::SignExtend(0xffff7fff, 16), 0x7fffU);
    EXPECT_EQ(riscv::SignExtend(0x80000000, 32), 0x80000000U);
    EXPECT_THROW(riscv::SignExtend(1, 0), std::invalid_argument);
    EXPECT_THROW(riscv::SignExtend(1, 33), std::invalid_argument);
}

TEST(InstructionTest, RegisterFields) {
    riscv::Instruction instruction(0x407302b3); // sub x5, x6, x7
    EXPECT_EQ(instruction.opcode, riscv::Opcode::Op);
    EXPECT_EQ(instruction.rd, 5U);
    EXPECT_EQ(instruction.funct3, 0U);
    EXPECT_EQ(instruction.rs1, 6U);
    EXPECT_EQ(instruction.rs2, 7U);
    EXPECT_EQ(instruction.funct7, 0x20U);
}

TEST(InstructionTest, UpperImmediateAndCsr) {
    EXPECT_EQ(riscv::Instruction(0xabcde537).UpperImmediate(), 0xabcde000U);
    EXPECT_EQ(riscv::Instruction(0xc0002573).CsrAddress(), 0xc00U);
}

TEST(InstructionTest, FusedOperands) {
    riscv::Instruction instruction(0xfa208243);
    EXPECT_EQ(instruction.opcode, riscv::Opcode::Fmadd);
    EXPECT_EQ(instruction.Rs3(), 31U);
    EXPECT_EQ(instruction.FloatFormat(), 1U);
}

TEST(InstructionTest, SignedOffsets) {
    EXPECT_EQ(riscv::Instruction(0xfff00513).Immediate(), 0xffffffffU);
    EXPECT_EQ(riscv::Instruction(0xfe512e23).StoreOffset(), 0xfffffffcU);
    EXPECT_EQ(riscv::Instruction(0xfe029ee3).BranchOffset(), 0xfffffffcU);
    EXPECT_EQ(riscv::Instruction(0xffdff06f).JumpOffset(), 0xfffffffcU);
    EXPECT_EQ(riscv::Instruction(0x000000e3).BranchOffset(), 0x800U);
    EXPECT_EQ(riscv::Instruction(0x0010006f).JumpOffset(), 0x800U);
}

} // namespace
