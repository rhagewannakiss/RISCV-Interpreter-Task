cmake_minimum_required(VERSION 3.21)

project(RiscvInterpreter LANGUAGES CXX)

set(CMAKE_CXX_EXTENSIONS OFF)

add_subdirectory(flags)
add_subdirectory(src)

option(BUILD_TESTING "Build the Google Test suite" OFF)
include(CTest)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
