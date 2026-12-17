#include "riscv/elf.hpp"

#include <cstddef>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <vector>

#include <elf.h>
#include <endian.h>

namespace riscv {

namespace {

class ElfFile {
  public:
    explicit ElfFile(const std::filesystem::path& path);

    ElfImage Load(Memory& memory) const;

  private:
    bool Contains(size_t offset, size_t size) const;
    void LoadSegment(const Elf32_Phdr& segment, Memory& memory) const;
    Word GlobalPointer() const;

    Elf32_Ehdr header_;
    std::vector<Byte> data_;
};

ElfFile::ElfFile(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input) {
        throw std::runtime_error("Cannot open ELF file: " + path.string());
    }

    const std::streamoff size = input.tellg();
    if (size < static_cast<std::streamoff>(sizeof(header_)) || size > 256 * 1024 * 1024) {
        throw std::runtime_error("Invalid ELF file size");
    }

    data_.resize(static_cast<size_t>(size));
    input.seekg(0);
    if (!input.read(reinterpret_cast<char*>(data_.data()), static_cast<std::streamsize>(size))) {
        throw std::runtime_error("Cannot read ELF file");
    }

    std::memcpy(&header_, data_.data(), sizeof(header_));
    const Byte* ident = header_.e_ident;
    if (std::memcmp(ident, ELFMAG, SELFMAG) != 0 || ident[EI_CLASS] != ELFCLASS32 ||
        ident[EI_DATA] != ELFDATA2LSB || ident[EI_VERSION] != EV_CURRENT ||
        le16toh(header_.e_type) != ET_EXEC || le16toh(header_.e_machine) != EM_RISCV ||
        le32toh(header_.e_version) != EV_CURRENT || le16toh(header_.e_ehsize) != sizeof(header_)) {
        throw std::runtime_error("Expected a little-endian RISC-V ELF32 executable");
    }

    const Word supported_flags = EF_RISCV_FLOAT_ABI_SINGLE;
    if (le32toh(header_.e_flags) & ~supported_flags) {
        throw std::runtime_error("Unsupported ELF flags (requires RV32I with optional M/F/Zbb)");
    }
}

bool ElfFile::Contains(size_t offset, size_t size) const {
    return offset <= data_.size() && size <= data_.size() - offset;
}

ElfImage ElfFile::Load(Memory& memory) const {
    const Word entry     = le32toh(header_.e_entry);
    const size_t headers = le32toh(header_.e_phoff);
    const size_t count   = le16toh(header_.e_phnum);

    if (le16toh(header_.e_phentsize) != sizeof(Elf32_Phdr) || count == 0 ||
        !Contains(headers, count * sizeof(Elf32_Phdr))) {
        throw std::runtime_error("Invalid ELF program header table");
    }

    for (size_t i = 0; i < count; i++) {
        Elf32_Phdr segment;
        std::memcpy(&segment, data_.data() + headers + i * sizeof(segment), sizeof(segment));

        Word type = le32toh(segment.p_type);
        if (type == PT_DYNAMIC || type == PT_INTERP) {
            throw std::runtime_error("Dynamic ELF executables are not supported");
        }
        if (type == PT_LOAD) {
            LoadSegment(segment, memory);
        }
    }

    if (entry % 4 != 0) {
        throw std::runtime_error("Misaligned ELF entry point");
    }
    memory.Access(entry, 4, Memory::Execute);
    return {entry, GlobalPointer()};
}

void ElfFile::LoadSegment(const Elf32_Phdr& segment, Memory& memory) const {
    const size_t offset    = le32toh(segment.p_offset);
    const Word address     = le32toh(segment.p_vaddr);
    const size_t file_size = le32toh(segment.p_filesz);
    const Word memory_size = le32toh(segment.p_memsz);
    const Word permissions = le32toh(segment.p_flags) & (PF_R | PF_W | PF_X);
    const Word alignment   = le32toh(segment.p_align);

    if (file_size > memory_size || !Contains(offset, file_size)) {
        throw std::runtime_error("Invalid ELF load segment");
    }
    if (alignment > 1 && ((alignment & (alignment - 1)) != 0 || address % alignment != offset % alignment)) {
        throw std::runtime_error("Invalid ELF load segment");
    }
    if (memory_size != 0) {
        memory.Map(address, memory_size, permissions, {data_.data() + offset, file_size});
    }
}

Word ElfFile::GlobalPointer() const {
    const size_t sections = le32toh(header_.e_shoff);
    const size_t count    = le16toh(header_.e_shnum);
    if (sections == 0 && count == 0) {
        return 0;
    }
    if (count == 0 || le16toh(header_.e_shentsize) != sizeof(Elf32_Shdr) ||
        !Contains(sections, count * sizeof(Elf32_Shdr))) {
        throw std::runtime_error("Invalid ELF section header table");
    }

    const Byte* table = data_.data() + sections;
    for (size_t i = 0; i < count; i++) {
        Elf32_Shdr section;
        std::memcpy(&section, table + i * sizeof(section), sizeof(section));

        Word type = le32toh(section.sh_type);
        if (type != SHT_SYMTAB && type != SHT_DYNSYM) {
            continue;
        }

        size_t offset = le32toh(section.sh_offset);
        size_t size   = le32toh(section.sh_size);
        size_t link   = le32toh(section.sh_link);
        if (le32toh(section.sh_entsize) != sizeof(Elf32_Sym) || size % sizeof(Elf32_Sym) != 0 ||
            link >= count || !Contains(offset, size)) {
            throw std::runtime_error("Invalid ELF symbol table");
        }

        Elf32_Shdr strings;
        std::memcpy(&strings, table + link * sizeof(strings), sizeof(strings));

        size_t string_offset = le32toh(strings.sh_offset);
        size_t string_size   = le32toh(strings.sh_size);
        if (le32toh(strings.sh_type) != SHT_STRTAB || !Contains(string_offset, string_size)) {
            throw std::runtime_error("Invalid ELF string table");
        }

        const char* names = reinterpret_cast<const char*>(data_.data() + string_offset);
        for (size_t pos = offset; pos < offset + size; pos += sizeof(Elf32_Sym)) {
            Elf32_Sym symbol;
            std::memcpy(&symbol, data_.data() + pos, sizeof(symbol));

            size_t name = le32toh(symbol.st_name);
            if (name >= string_size) {
                throw std::runtime_error("Invalid ELF symbol name");
            }
            if (!std::memchr(names + name, '\0', string_size - name)) {
                throw std::runtime_error("Unterminated ELF symbol name");
            }
            if (le16toh(symbol.st_shndx) != SHN_UNDEF &&
                std::strcmp(names + name, "__global_pointer$") == 0) {
                return le32toh(symbol.st_value);
            }
        }
    }
    return 0;
}

} // namespace

ElfImage LoadElf(const std::filesystem::path& path, Memory& memory) {
    ElfFile file(path);
    return file.Load(memory);
}

} // namespace riscv
