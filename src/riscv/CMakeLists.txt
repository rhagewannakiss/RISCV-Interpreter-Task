add_library(riscv
    cpu.cpp
    elf.cpp
    float.cpp
    instruction.cpp
    integer.cpp
    memory.cpp
    system.cpp
)

target_include_directories(riscv
    PUBLIC
        ${PROJECT_SOURCE_DIR}/include
)

target_link_libraries(riscv
    PUBLIC
        flags
)
