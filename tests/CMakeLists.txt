find_package(GTest REQUIRED)

add_executable(riscv_tests
    riscv_test.cpp
    interpreter_test.cpp
)

target_link_libraries(riscv_tests
    PRIVATE
        riscv
        GTest::gtest_main
)

add_dependencies(riscv_tests riscv-interpreter)
target_compile_definitions(riscv_tests
    PRIVATE
        INTERPRETER_PATH="$<TARGET_FILE:riscv-interpreter>"
)

include(GoogleTest)
gtest_add_tests(TARGET riscv_tests TEST_LIST tests)
set_tests_properties(${tests} PROPERTIES TIMEOUT 15)
