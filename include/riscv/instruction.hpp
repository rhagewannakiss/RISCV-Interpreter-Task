#ifndef INSTRUCTION_HPP_
#define INSTRUCTION_HPP_

#include "riscv/bits.hpp"

namespace riscv {

enum class Opcode : unsigned {
    Load       = 0x03,
    LoadFloat  = 0x07,
    Fence      = 0x0f,
    OpImm      = 0x13,
    Auipc      = 0x17,
    Store      = 0x23,
    StoreFloat = 0x27,
    Op         = 0x33,
    Lui        = 0x37,
    Fmadd      = 0x43,
    Fmsub      = 0x47,
    Fnmsub     = 0x4b,
    Fnmadd     = 0x4f,
    OpFloat    = 0x53,
    Branch     = 0x63,
    Jalr       = 0x67,
    Jal        = 0x6f,
    System     = 0x73
};

struct Instruction {
    explicit Instruction(Word instruction);

    Word Immediate() const;
    Word UpperImmediate() const;
    Word StoreOffset() const;
    Word BranchOffset() const;
    Word JumpOffset() const;
    unsigned CsrAddress() const;
    unsigned Rs3() const;
    unsigned FloatFormat() const;
    [[noreturn]] void Illegal() const;

    Word bits;
    Opcode opcode;
    unsigned rd;
    unsigned funct3;
    unsigned rs1;
    unsigned rs2;
    unsigned funct7;
};

} // namespace riscv

#endif // INSTRUCTION_HPP_
