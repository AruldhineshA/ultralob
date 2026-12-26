#!/usr/bin/env bash
set -euo pipefail

# One-shot Linux verification script for UltraLOB (Phase 1 & Phase 2).
# Requires: cmake >= 3.20, g++ (or clang++), ninja/make, valgrind (optional), libgtest-dev (optional).

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT_DIR"

echo "=== [1/5] Debug Build + CTest (gdb / valgrind ready) ==="
cmake --preset debug
cmake --build --preset debug -j
ctest --preset debug

echo "=== [2/5] Release Build + CTest + Benchmark ==="
cmake --preset release
cmake --build --preset release -j
ctest --preset release
./build/release/benchmarks/ultralob_bench

echo "=== [3/5] AddressSanitizer + UBSan ==="
cmake --preset asan
cmake --build --preset asan -j
ctest --preset asan

echo "=== [4/5] ThreadSanitizer (data-race check on SPSC pipeline) ==="
cmake --preset tsan
cmake --build --preset tsan -j
ctest --preset tsan

if command -v valgrind >/dev/null 2>&1; then
    echo "=== [5/5] Valgrind Memcheck (zero leaks expected) ==="
    valgrind --leak-check=full --show-leak-kinds=all --error-exitcode=1 \
        ./build/debug/tests/test_c_api
    valgrind --leak-check=full --show-leak-kinds=all --error-exitcode=1 \
        ./build/debug/ultralob_cli >/dev/null
    echo "Valgrind PASS: 0 bytes definitely lost."
else
    echo "=== [5/5] Skipping Valgrind (install via: sudo apt install valgrind) ==="
fi

echo "=== All checks completed successfully! ==="
