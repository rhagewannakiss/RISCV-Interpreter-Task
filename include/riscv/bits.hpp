#ifndef BITS_HPP_
#define BITS_HPP_

#include <bit>
#include <cstdint>
#include <stdexcept>

namespace riscv {

using Byte = std::uint8_t;
using Word = std::uint32_t;

inline Word SignExtend(Word value, unsigned bits) {
    if (bits == 0 || bits > 32) {
        throw std::invalid_argument("Invalid sign extension width");
    }
    const Word mask = 0xffffffffU >> (32 - bits);
    const Word sign = 1U << (bits - 1);
    return ((value & mask) ^ sign) - sign;
}

inline std::int32_t Signed(Word value) {
    return std::bit_cast<std::int32_t>(value);
}

} // namespace riscv

#endif // BITS_HPP_
