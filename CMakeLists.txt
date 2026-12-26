cmake_minimum_required(VERSION 3.20)

project(ultralob
    VERSION 0.2.0
    DESCRIPTION "Low-Latency Limit Order Book & Order Matching Engine"
    LANGUAGES C CXX
)

# ---------------------------------------------------------------------------
# Language Standards & Build Hygiene
# ---------------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ---------------------------------------------------------------------------
# Options
# ---------------------------------------------------------------------------
option(ULTRALOB_BUILD_TESTS      "Build unit, integration, and C-ABI tests" ON)
option(ULTRALOB_BUILD_BENCHMARKS "Build throughput and latency benchmarks"  ON)
option(ULTRALOB_ENABLE_ASAN      "Enable AddressSanitizer + UBSan"          OFF)
option(ULTRALOB_ENABLE_TSAN      "Enable ThreadSanitizer"                   OFF)
option(ULTRALOB_WARNINGS_AS_ERR  "Treat compiler warnings as errors"        ON)

if(ULTRALOB_ENABLE_ASAN AND ULTRALOB_ENABLE_TSAN)
    message(FATAL_ERROR "Cannot enable both ASan and TSan simultaneously.")
endif()

# ---------------------------------------------------------------------------
# Compiler Warnings & Sanitizers Helper
# ---------------------------------------------------------------------------
add_library(ultralob_compile_options INTERFACE)

if(MSVC)
    target_compile_options(ultralob_compile_options INTERFACE /W4 /permissive-)
    if(ULTRALOB_WARNINGS_AS_ERR)
        target_compile_options(ultralob_compile_options INTERFACE /WX)
    endif()
else()
    target_compile_options(ultralob_compile_options INTERFACE
        -Wall
        -Wextra
        -Wpedantic
        -Wconversion
        -Wsign-conversion
        -Wshadow
    )
    if(ULTRALOB_WARNINGS_AS_ERR)
        target_compile_options(ultralob_compile_options INTERFACE -Werror)
    endif()

    if(ULTRALOB_ENABLE_ASAN)
        target_compile_options(ultralob_compile_options INTERFACE -fsanitize=address,undefined -fno-omit-frame-pointer -g)
        target_link_options(ultralob_compile_options INTERFACE -fsanitize=address,undefined)
    elseif(ULTRALOB_ENABLE_TSAN)
        target_compile_options(ultralob_compile_options INTERFACE -fsanitize=thread -fno-omit-frame-pointer -g)
        target_link_options(ultralob_compile_options INTERFACE -fsanitize=thread)
    endif()
endif()

find_package(Threads REQUIRED)

# ---------------------------------------------------------------------------
# Core Library (C++20 + C11 ABI)
# ---------------------------------------------------------------------------
add_library(ultralob_core STATIC
    src/order_book.cpp
    src/matching_engine.cpp
    src/market_data.cpp
    src/pipeline.cpp
    src/c_api.cpp
)

target_include_directories(ultralob_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(ultralob_core
    PUBLIC
        Threads::Threads
    PRIVATE
        ultralob_compile_options
)

# ---------------------------------------------------------------------------
# CLI Demo Executable
# ---------------------------------------------------------------------------
add_executable(ultralob_cli src/main.cpp)
target_link_libraries(ultralob_cli
    PRIVATE
        ultralob_core
        ultralob_compile_options
)

# ---------------------------------------------------------------------------
# Tests & Benchmarks
# ---------------------------------------------------------------------------
if(ULTRALOB_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(ULTRALOB_BUILD_BENCHMARKS)
    add_subdirectory(benchmarks)
endif()
