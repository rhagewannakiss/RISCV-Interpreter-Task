#include "riscv/memory.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <utility>

namespace riscv {

namespace {

void CheckWidth(unsigned size) {
    if (size != 1 && size != 2 && size != 4) {
        throw std::runtime_error("Invalid memory access width");
    }
}

} // namespace

void Memory::Map(Word address, Word size, unsigned permissions, std::span<const Byte> data) {
    const size_t max_memory = 256 * 1024 * 1024;
    const std::uint64_t end = static_cast<std::uint64_t>(address) + size;

    if (size == 0 || data.size() > size || end > (1ULL << 32)) {
        throw std::runtime_error("Invalid memory region");
    }
    if (size > max_memory - allocated_) {
        throw std::runtime_error("Guest memory exceeds 256 MiB");
    }

    for (size_t i = 0; i < regions_.size(); i++) {
        const Region& region = regions_[i];

        const std::uint64_t region_end = static_cast<std::uint64_t>(region.address) + region.data.size();
        if (address < region_end && region.address < end) {
            throw std::runtime_error("Overlapping memory regions");
        }
    }

    Region region{address, permissions, std::vector<Byte>(size, 0)};
    if (!data.empty()) {
        std::memcpy(region.data.data(), data.data(), data.size());
    }
    regions_.push_back(std::move(region));
    allocated_ += size;
}

std::span<Byte> Memory::Access(Word address, size_t size, unsigned permission) {
    for (size_t i = 0; i < regions_.size(); i++) {
        Region& region = regions_[i];
        if (address < region.address || (region.permissions & permission) != permission) {
            continue;
        }

        size_t offset = address - region.address;
        if (offset <= region.data.size() && size <= region.data.size() - offset) {
            return {region.data.data() + offset, size};
        }
    }

    char message[96];
    std::snprintf(message, sizeof(message), "Invalid memory access at 0x%x (size %zu)", address, size);
    throw std::runtime_error(message);
}

Word Memory::Load(Word address, unsigned size, unsigned permission) {
    CheckWidth(size);
    std::span<const Byte> data = Access(address, size, permission);

    Word value = 0;
    for (unsigned i = 0; i < size; i++) {
        value |= static_cast<Word>(data[i]) << (8 * i);
    }
    return value;
}

void Memory::Store(Word address, unsigned size, Word value) {
    CheckWidth(size);
    std::span<Byte> data = Access(address, size, Write);

    for (unsigned i = 0; i < size; i++) {
        data[i] = static_cast<Byte>(value >> (8 * i));
    }
}

} // namespace riscv
