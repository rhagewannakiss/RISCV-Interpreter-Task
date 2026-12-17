#include "riscv/instruction.hpp"

#include <cstdio>
#include <stdexcept>

namespace riscv {

Instruction::Instruction(Word instruction) {
    bits   = instruction;
    opcode = static_cast<Opcode>(bits & 0x7f);
    rd     = (bits >> 7) & 31;
    funct3 = (bits >> 12) & 7;
    rs1    = (bits >> 15) & 31;
    rs2    = (bits >> 20) & 31;
    funct7 = bits >> 25;
}

Word Instruction::Immediate() const {
    return SignExtend(bits >> 20, 12);
}

Word Instruction::UpperImmediate() const {
    return bits & 0xfffff000;
}

Word Instruction::StoreOffset() const {
    return SignExtend((funct7 << 5) | rd, 12);
}

Word Instruction::BranchOffset() const {
    Word offset =
        ((bits >> 19) & 0x1000) | ((bits << 4) & 0x800) | ((bits >> 20) & 0x7e0) | ((bits >> 7) & 0x1e);
    return SignExtend(offset, 13);
}

Word Instruction::JumpOffset() const {
    Word offset = ((bits >> 31) << 20) | (bits & 0xff000) | ((bits >> 9) & 0x800) | ((bits >> 20) & 0x7fe);
    return SignExtend(offset, 21);
}

unsigned Instruction::CsrAddress() const {
    return bits >> 20;
}

unsigned Instruction::Rs3() const {
    return bits >> 27;
}

unsigned Instruction::FloatFormat() const {
    return funct7 & 3;
}

void Instruction::Illegal() const {
    char message[64];
    std::snprintf(message, sizeof(message), "Unsupported instruction 0x%x", bits);
    throw std::runtime_error(message);
}

} // namespace riscv
