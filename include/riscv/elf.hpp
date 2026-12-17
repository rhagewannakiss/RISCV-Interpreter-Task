#ifndef ELF_HPP_
#define ELF_HPP_

#include <filesystem>

#include "riscv/bits.hpp"
#include "riscv/memory.hpp"

namespace riscv {

struct ElfImage {
    Word entry;
    Word global_pointer;
};

ElfImage LoadElf(const std::filesystem::path& path, Memory& memory);

} // namespace riscv

#endif // ELF_HPP_
