add_subdirectory(riscv)

add_executable(riscv-interpreter main.cpp)

target_link_libraries(riscv-interpreter
    PRIVATE
        riscv
)
