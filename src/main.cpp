#include <cstdio>
#include <exception>
#include <string>
#include <vector>

#include "riscv/cpu.hpp"

int main(const int argc, const char* argv[]) {
    if (argc < 2) {
        std::fputs("Usage: riscv-interpreter <elf-file> [arguments...]\n", stderr);
        return 1;
    }

    try {
        std::vector<std::string> arguments;
        for (int i = 1; i < argc; i++) {
            arguments.emplace_back(argv[i]);
        }

        riscv::Cpu cpu(argv[1], arguments);
        return cpu.Run();
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
