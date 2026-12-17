.DEFAULT_GOAL := compile
MAKEFLAGS += --no-print-directory

BUILD_TYPE ?= Release
BUILD_TESTING ?= $(if $(filter test-cpp,$(MAKECMDGOALS)),ON,OFF)
BUILD_DIR ?= $(if $(filter Debug,$(BUILD_TYPE)),build-debug,build)
JOBS ?= 2
INPUT ?=
ARGS ?=
TASK_DIR ?= $(CURDIR)/riscv-interpreter-task
GUEST_DIR = $(abspath $(BUILD_DIR))/guest
TASK_FLAGS = -C "$(TASK_DIR)" OBJ_DIR="$(GUEST_DIR)/obj" BIN_DIR="$(GUEST_DIR)/bin"

.PHONY: all configure compile build debug release test test-cpp guest-tests test-task run clean help

all: compile

build: compile

configure:
	cmake -S . -B "$(BUILD_DIR)" -DCMAKE_BUILD_TYPE="$(BUILD_TYPE)" -DBUILD_TESTING="$(BUILD_TESTING)"

compile: configure
	cmake --build "$(BUILD_DIR)" --parallel "$(JOBS)"

debug:
	$(MAKE) compile BUILD_TYPE=Debug

release:
	$(MAKE) compile BUILD_TYPE=Release

test-cpp: compile
	ctest --test-dir "$(BUILD_DIR)" --output-on-failure --no-tests=error

guest-tests:
	$(MAKE) $(TASK_FLAGS) all

test-task: test

test: private SHELL := /bin/bash
test: compile
	@set -o pipefail; timeout 120 $(MAKE) $(TASK_FLAGS) test INTERPRETER="$(abspath $(BUILD_DIR))/src/riscv-interpreter" | \
	    awk '{print} /^PASS:/ {passed++} /^FAIL:/ {failed++} END {exit (!passed || failed)}'

run:
	@test -x "$(BUILD_DIR)/src/riscv-interpreter" || { printf '%s\n' 'Run make compile first with the same BUILD_TYPE and BUILD_DIR.' >&2; exit 1; }
	@test -n "$(INPUT)" || { printf '%s\n' 'Usage: make run INPUT=path/to/program.elf [ARGS="..."]' >&2; exit 1; }
	"$(BUILD_DIR)/src/riscv-interpreter" "$(INPUT)" $(ARGS)

clean:
	@if [ -f "$(BUILD_DIR)/CMakeCache.txt" ]; then \
	    cmake --build "$(BUILD_DIR)" --target clean; \
	fi
	cmake -E rm -rf "$(BUILD_DIR)/guest"
	@printf '%s\n' 'Clean complete'

help:
	@printf '%s\n' \
	    'make                  Build the project (Release by default)' \
	    'make compile          Build the project explicitly' \
	    'make debug            Build with debug information and sanitizers' \
	    'make release          Build with optimizations' \
	    'make test             Run tests from riscv-interpreter-task' \
	    'make test-cpp         Run the C++ tests with Google Test' \
	    'make guest-tests      Build the assignment programs' \
	    'make run              Run an ELF file with optional arguments' \
	    'make clean            Clean build outputs and assignment binaries' \
	    'make run INPUT=path/to/program.elf ARGS="one two"' \
	    'Options: BUILD_TYPE, BUILD_DIR, JOBS (default: 2), INPUT, ARGS, TASK_DIR'
