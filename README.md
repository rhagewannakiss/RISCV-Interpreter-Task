# ***RISC-V Interpreter***

### Description

Runs statically linked, little-endian RISC-V ELF32 programs. Supports RV32I, M, F and Zbb instructions, command-line arguments and standard I/O.

### Requirements

- Linux, C++20, CMake 3.21+ and Make
- `gcc-riscv64-unknown-elf` and `riscv-interpreter-task/` for `make test`
- Google Test for `make test-cpp`

### Installation

```sh
git clone git@github.com:rhagewannakiss/RISCV-Interpreter-Task.git
cd RISCV-Interpreter-Task
```

### Build

```sh
make compile    # Build the interpreter
make test       # Run assignment tests
make test-cpp   # Run C++ tests
make help       # Show all commands
```

### Usage

```sh
./build/src/riscv-interpreter program.elf arg1 arg2
```
