add_executable(ultralob_bench bench_matching_engine.cpp)
target_link_libraries(ultralob_bench
    PRIVATE
        ultralob_core
        ultralob_compile_options
)
