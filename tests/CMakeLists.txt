include(FetchContent)
include(CTest)

FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.16.0.zip
    SYSTEM
)
# googletest is only a test dependency; keep it out of `cmake --install`.
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)
# gtest's own code doesn't need optimizing, and -O3 makes gtest-all.cc one of
# the slowest TUs.
target_compile_options(gtest PRIVATE -O0)
target_compile_options(gtest_main PRIVATE -O0)

# Each line is one unity group when RJK_DUCK_UNITY_BUILD_TESTS is on. Every TU
# pays several seconds for instantiations that duck.hpp itself triggers, so
# grouping saves that per file. Groups pair heavy files with light ones so that
# no group bounds a parallel build; a file outside any group builds alone.
set(test_groups
    "test_operators.cpp test_construction.cpp"
    "test_subsumption.cpp test_variadic_operators.cpp"
    "test_overloads.cpp test_like.cpp"
    "test_duck_view.cpp test_copy_move.cpp"
    "test_rejection.cpp test_stdlib.cpp"
    "test_return_deduction.cpp test_access.cpp"
    "test_multiple_traits.cpp test_lifetime.cpp"
    "test_constexpr.cpp test_impl.cpp test_why_not.cpp"
    "allocators/basic.cpp allocators/swap.cpp allocators/select_on_copy.cpp"
    "allocators/conversion.cpp allocators/extended_constructor.cpp allocators/valueless.cpp"
    "allocators/propagation.cpp allocators/exception_safety.cpp allocators/pmr.cpp")

set(test_options
    -Werror -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wno-error=maybe-uninitialized)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    # Collect garbage less often. GCC trunk snapshots collect at every chance,
    # so this saves about a fifth of their time for about twice the memory.
    list(APPEND test_options "SHELL:--param ggc-min-expand=100" "SHELL:--param ggc-min-heapsize=1048576")
endif()

add_executable(rjk_duck_tests)
set(group_index 0)
foreach(group IN LISTS test_groups)
    separate_arguments(group_sources UNIX_COMMAND "${group}")
    target_sources(rjk_duck_tests PRIVATE ${group_sources})
    set_source_files_properties(${group_sources} PROPERTIES UNITY_GROUP group${group_index})
    math(EXPR group_index "${group_index} + 1")
endforeach()
set_target_properties(rjk_duck_tests PROPERTIES
    UNITY_BUILD ${RJK_DUCK_UNITY_BUILD_TESTS}
    UNITY_BUILD_MODE GROUP)

target_compile_options(rjk_duck_tests PRIVATE ${test_options})
target_link_libraries(rjk_duck_tests PRIVATE rjk::duck GTest::gtest_main)
# Every test TU includes both; parsing them once saves seconds per TU.
target_precompile_headers(rjk_duck_tests PRIVATE <rjk/duck.hpp> <gtest/gtest.h>)

if(RJK_DUCK_SANITIZE)
    # The null, alignment and vptr checks are disabled because GCC trunk
    # (seen with 17.0.0 20261025) rejects consteval calls in instrumented
    # code ("call to consteval function ... is not a constant expression",
    # then an ICE in cp_gimplify_expr) in tests/test_duck_view.cpp. Each of
    # the three triggers it on its own. nonnull-attribute and
    # returns-nonnull-attribute are disabled for the same family of bug: they
    # make vtable address comparisons in tests/test_constexpr.cpp "not a
    # constant expression" (seen with 20261004 and 20261101).
    set(RJK_DUCK_SANITIZER_FLAGS
        -fsanitize=address,undefined
        -fno-sanitize=null,alignment,vptr,nonnull-attribute,returns-nonnull-attribute
        -fno-sanitize-recover=undefined
        -fno-omit-frame-pointer)
    target_compile_options(rjk_duck_tests PRIVATE ${RJK_DUCK_SANITIZER_FLAGS})
    target_link_options(rjk_duck_tests PRIVATE ${RJK_DUCK_SANITIZER_FLAGS})
endif()

# Ducks without rjk::rtti must work without RTTI.
add_executable(rjk_duck_tests_no_rtti test_no_rtti.cpp)
target_compile_options(rjk_duck_tests_no_rtti PRIVATE -fno-rtti ${test_options})
target_link_libraries(rjk_duck_tests_no_rtti PRIVATE rjk::duck GTest::gtest_main)

# Errors are reported by static_assert instead of a throw without exceptions.
add_executable(rjk_duck_tests_no_exceptions test_no_exceptions.cpp)
target_compile_options(rjk_duck_tests_no_exceptions PRIVATE -fno-exceptions ${test_options})
target_link_libraries(rjk_duck_tests_no_exceptions PRIVATE rjk::duck GTest::gtest_main)

add_subdirectory(compile_fail)

include(GoogleTest)
gtest_discover_tests(rjk_duck_tests)
gtest_discover_tests(rjk_duck_tests_no_rtti)
gtest_discover_tests(rjk_duck_tests_no_exceptions)
