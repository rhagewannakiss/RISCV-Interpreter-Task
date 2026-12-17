#include "riscv/cpu.hpp"

#include <cerrno>
#include <stdexcept>

#include <unistd.h>

namespace riscv {

namespace {

enum class Syscall : Word {
    Read      = 63,
    Write     = 64,
    Exit      = 93,
    ExitGroup = 94
};

enum class Csr : unsigned {
    Fflags      = 0x001,
    Frm         = 0x002,
    Fcsr        = 0x003,
    Cycle       = 0xc00,
    Time        = 0xc01,
    Instret     = 0xc02,
    CycleHigh   = 0xc80,
    TimeHigh    = 0xc81,
    InstretHigh = 0xc82
};

} // namespace

void Cpu::ExecuteSystem(const Instruction& instruction) {
    if (instruction.bits == 0x00000073) {
        SystemCall();
        return;
    }
    if (instruction.bits == 0x00100073) {
        throw std::runtime_error("Guest breakpoint");
    }

    const unsigned operation = instruction.funct3 & 3;
    if (operation == 0) {
        instruction.Illegal();
    }

    const unsigned rs1  = instruction.rs1;
    const Word source   = (instruction.funct3 & 4) != 0 ? rs1 : registers_[rs1];
    const Word previous = ReadCsr(instruction);

    if (operation == 1) {
        WriteCsr(instruction, source);
    } else if (rs1 != Zero) {
        Word updated = operation == 2 ? previous | source : previous & ~source;
        WriteCsr(instruction, updated);
    }
    SetRegister(instruction.rd, previous);
}

Word Cpu::ReadCsr(const Instruction& instruction) const {
    switch (static_cast<Csr>(instruction.CsrAddress())) {
    case Csr::Fflags:
        return fcsr_ & 31;
    case Csr::Frm:
        return (fcsr_ >> 5) & 7;
    case Csr::Fcsr:
        return fcsr_;
    case Csr::Cycle:
    case Csr::Time:
    case Csr::Instret:
        return static_cast<Word>(instructions_);
    case Csr::CycleHigh:
    case Csr::TimeHigh:
    case Csr::InstretHigh:
        return static_cast<Word>(instructions_ >> 32);
    default:
        instruction.Illegal();
    }
}

void Cpu::WriteCsr(const Instruction& instruction, Word value) {
    switch (static_cast<Csr>(instruction.CsrAddress())) {
    case Csr::Fflags:
        fcsr_ = (fcsr_ & ~31U) | (value & 31);
        break;
    case Csr::Frm:
        fcsr_ = (fcsr_ & 31) | ((value & 7) << 5);
        break;
    case Csr::Fcsr:
        fcsr_ = value & 0xff;
        break;
    default:
        instruction.Illegal();
    }
}

void Cpu::SystemCall() {
    const Syscall call = static_cast<Syscall>(registers_[A7]);
    if (call == Syscall::Exit || call == Syscall::ExitGroup) {
        exit_code_ = static_cast<int>(registers_[A0] & 0xff);
        halted_    = true;
        return;
    }
    if (call != Syscall::Read && call != Syscall::Write) {
        SetRegister(A0, static_cast<Word>(-ENOSYS));
        return;
    }

    const Word fd      = registers_[A0];
    const bool reading = call == Syscall::Read;
    if ((reading && fd != STDIN_FILENO) || (!reading && fd != STDOUT_FILENO && fd != STDERR_FILENO)) {
        SetRegister(A0, static_cast<Word>(-EBADF));
        return;
    }

    const size_t max_size = 0x7ffff000U;
    size_t size           = registers_[A2];
    if (size > max_size) {
        size = max_size;
    }
    if (size == 0) {
        SetRegister(A0, 0);
        return;
    }

    const unsigned permission = reading ? Memory::Write : Memory::Read;
    Byte* buffer;
    try {
        buffer = memory_.Access(registers_[A1], size, permission).data();
    } catch (const std::runtime_error&) {
        SetRegister(A0, static_cast<Word>(-EFAULT));
        return;
    }

    ssize_t result;
    if (reading) {
        result = ::read(STDIN_FILENO, buffer, size);
    } else {
        result = ::write(static_cast<int>(fd), buffer, size);
    }
    if (result < 0) {
        result = -errno;
    }
    SetRegister(A0, static_cast<Word>(result));
}

} // namespace riscv
