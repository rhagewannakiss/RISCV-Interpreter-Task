#ifndef MEMORY_HPP_
#define MEMORY_HPP_

#include <cstddef>
#include <span>
#include <vector>

#include "riscv/bits.hpp"

namespace riscv {

class Memory {
  public:
    enum Permission : unsigned {
        Execute = 1,
        Write   = 2,
        Read    = 4
    };

    void Map(Word address, Word size, unsigned permissions, std::span<const Byte> data = {});
    std::span<Byte> Access(Word address, size_t size, unsigned permission);
    Word Load(Word address, unsigned size, unsigned permission = Read);
    void Store(Word address, unsigned size, Word value);

  private:
    struct Region {
        Word address;
        unsigned permissions;
        std::vector<Byte> data;
    };

    std::vector<Region> regions_;
    size_t allocated_ = 0;
};

} // namespace riscv

#endif // MEMORY_HPP_
