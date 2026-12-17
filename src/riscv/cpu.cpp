#include "riscv/cpu.hpp"

#include <cstdio>
#include <cstring>
#include <stdexcept>

#include "riscv/elf.hpp"

namespace riscv {

Cpu::Cpu(const std::filesystem::path& path, std::span<const std::string> arguments) {
    const ElfImage image = LoadElf(path, memory_);

    pc_ = image.entry;

    registers_[Gp] = image.global_pointer;
    InitializeStack(arguments);
}

void Cpu::InitializeStack(std::span<const std::string> arguments) {
    constexpr Word stack_top  = 0x80000000;
    constexpr Word stack_size = 8 * 1024 * 1024;
    const Word stack_bottom   = stack_top - stack_size;

    memory_.Map(stack_bottom, stack_size, Memory::Read | Memory::Write);
    Word stack = stack_top;
    for (size_t i = 0; i < arguments.size(); i++) {
        size_t length = arguments[i].size();
        if (length >= stack - stack_bottom) {
            throw std::runtime_error("Arguments exceed guest stack size");
        }
        stack -= static_cast<Word>(length + 1);
    }

    // Five extra words for argc, two null pointers and the AT_NULL pair.
    const size_t table_size = (arguments.size() + 5) * 4;
    if (table_size + 15 > stack - stack_bottom) {
        throw std::runtime_error("Argument table exceeds guest stack size");
    }

    stack          = (stack - static_cast<Word>(table_size)) & ~15U;
    registers_[Sp] = stack;
    memory_.Store(stack, 4, static_cast<Word>(arguments.size()));

    Word address = stack_top;
    for (size_t i = 0; i < arguments.size(); i++) {
        const size_t size = arguments[i].size() + 1;
        address -= static_cast<Word>(size);
        Byte* dest = memory_.Access(address, size, Memory::Write).data();
        std::memcpy(dest, arguments[i].c_str(), size);

        stack += 4;
        memory_.Store(stack, 4, address);
    }
}

int Cpu::Run() {
    try {
        while (!halted_) {
            Step();
            instructions_++;
        }
    } catch (const std::exception& error) {
        char location[32];
        std::snprintf(location, sizeof(location), " (pc=0x%x)", pc_);
        throw std::runtime_error(std::string(error.what()) + location);
    }
    return exit_code_;
}

void Cpu::SetRegister(unsigned index, Word value) {
    if (index != Zero) {
        registers_[index] = value;
    }
}

Word Cpu::Jump(const Instruction& instruction, Word target) {
    if (target % 4 != 0) {
        throw std::runtime_error("Misaligned jump target");
    }
    SetRegister(instruction.rd, pc_ + 4);
    return target;
}

bool Cpu::BranchTaken(const Instruction& instruction, Word lhs, Word rhs) const {
    switch (instruction.funct3) {
    case 0:
        return lhs == rhs;
    case 1:
        return lhs != rhs;
    case 4:
        return Signed(lhs) < Signed(rhs);
    case 5:
        return Signed(lhs) >= Signed(rhs);
    case 6:
        return lhs < rhs;
    case 7:
        return lhs >= rhs;
    default:
        instruction.Illegal();
    }
}

Word Cpu::Load(const Instruction& instruction, Word address) {
    switch (instruction.funct3) {
    case 0:
        return SignExtend(memory_.Load(address, 1), 8);
    case 1:
        return SignExtend(memory_.Load(address, 2), 16);
    case 2:
        return memory_.Load(address, 4);
    case 4:
        return memory_.Load(address, 1);
    case 5:
        return memory_.Load(address, 2);
    default:
        instruction.Illegal();
    }
}

void Cpu::Step() {
    const Instruction instruction(memory_.Load(pc_, 4, Memory::Execute));
    const unsigned rd = instruction.rd;
    const Word lhs    = registers_[instruction.rs1];
    const Word rhs    = registers_[instruction.rs2];

    Word next = pc_ + 4;
    switch (instruction.opcode) {
    case Opcode::Lui:
        SetRegister(rd, instruction.UpperImmediate());
        break;
    case Opcode::Auipc:
        SetRegister(rd, pc_ + instruction.UpperImmediate());
        break;
    case Opcode::Jal:
        next = Jump(instruction, pc_ + instruction.JumpOffset());
        break;
    case Opcode::Jalr:
        if (instruction.funct3 != 0) {
            instruction.Illegal();
        }
        next = Jump(instruction, (lhs + instruction.Immediate()) & ~1U);
        break;
    case Opcode::Branch:
        if (BranchTaken(instruction, lhs, rhs)) {
            next = pc_ + instruction.BranchOffset();
            if (next % 4 != 0) {
                throw std::runtime_error("Misaligned branch target");
            }
        }
        break;
    case Opcode::Load:
        SetRegister(rd, Load(instruction, lhs + instruction.Immediate()));
        break;
    case Opcode::Store:
        if (instruction.funct3 > 2) {
            instruction.Illegal();
        }
        memory_.Store(lhs + instruction.StoreOffset(), 1U << instruction.funct3, rhs);
        break;
    case Opcode::OpImm:
        SetRegister(rd, ImmediateOperation(instruction, lhs));
        break;
    case Opcode::Op:
        SetRegister(rd, IntegerOperation(instruction, lhs, rhs));
        break;
    case Opcode::Fence:
        if (instruction.funct3 > 1) {
            instruction.Illegal();
        }
        break;
    case Opcode::System:
        ExecuteSystem(instruction);
        break;
    case Opcode::LoadFloat:
        if (instruction.funct3 != 2) {
            instruction.Illegal();
        }
        floats_[rd] = memory_.Load(lhs + instruction.Immediate(), 4);
        break;
    case Opcode::StoreFloat:
        if (instruction.funct3 != 2) {
            instruction.Illegal();
        }
        memory_.Store(lhs + instruction.StoreOffset(), 4, floats_[instruction.rs2]);
        break;
    case Opcode::Fmadd:
    case Opcode::Fmsub:
    case Opcode::Fnmsub:
    case Opcode::Fnmadd:
    case Opcode::OpFloat:
        ExecuteFloat(instruction);
        break;
    default:
        instruction.Illegal();
    }
    pc_ = next;
}

} // namespace riscv
