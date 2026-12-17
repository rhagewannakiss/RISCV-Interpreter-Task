#ifndef CPU_HPP_
#define CPU_HPP_

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>

#include "riscv/bits.hpp"
#include "riscv/instruction.hpp"
#include "riscv/memory.hpp"

namespace riscv {

class Cpu {
  public:
    Cpu(const std::filesystem::path& path, std::span<const std::string> arguments);

    int Run();

  private:
    enum Register : unsigned {
        Zero = 0,
        Sp   = 2,
        Gp   = 3,
        A0   = 10,
        A1   = 11,
        A2   = 12,
        A7   = 17
    };

    void InitializeStack(std::span<const std::string> arguments);
    void Step();
    void SetRegister(unsigned index, Word value);

    void ExecuteSystem(const Instruction& instruction);
    void SystemCall();
    Word ReadCsr(const Instruction& instruction) const;
    void WriteCsr(const Instruction& instruction, Word value);

    Word Jump(const Instruction& instruction, Word target);
    bool BranchTaken(const Instruction& instruction, Word lhs, Word rhs) const;
    Word Load(const Instruction& instruction, Word address);
    Word IntegerOperation(const Instruction& instruction, Word lhs, Word rhs) const;
    Word ImmediateOperation(const Instruction& instruction, Word lhs) const;

    void ExecuteFloat(const Instruction& instruction);
    void FloatArithmetic(const Instruction& instruction);
    Word FloatToInteger(Word bits, bool is_unsigned, unsigned rounding);
    Word FloatMinMax(Word lhs, Word rhs, bool maximum);
    Word CompareFloats(Word lhs, Word rhs, unsigned operation);

    Memory memory_;
    Word registers_[32]{};
    Word floats_[32]{};
    Word pc_   = 0;
    Word fcsr_ = 0;

    std::uint64_t instructions_ = 0;

    bool halted_   = false;
    int exit_code_ = 0;
};

} // namespace riscv

#endif // CPU_HPP_
