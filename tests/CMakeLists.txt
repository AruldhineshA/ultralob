# Pure C11 ABI integration test (runs with zero external dependencies)
add_executable(test_c_api test_c_api.c)
target_link_libraries(test_c_api PRIVATE ultralob_core)
if(NOT MSVC)
    target_compile_options(test_c_api PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME c_api_test COMMAND test_c_api)

# GoogleTest-based C++20 unit and concurrency test suite
find_package(GTest QUIET)
if(NOT GTest_FOUND)
    include(FetchContent)
    FetchContent_Declare(
        googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG        v1.14.0
    )
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
endif()

include(GoogleTest)

add_executable(ultralob_tests
    test_order_book.cpp
    test_matching_engine.cpp
    test_spsc_pipeline.cpp
)

target_link_libraries(ultralob_tests
    PRIVATE
        ultralob_core
        ultralob_compile_options
        GTest::gtest_main
)

gtest_discover_tests(ultralob_tests)
