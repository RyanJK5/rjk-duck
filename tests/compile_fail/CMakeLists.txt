# Each file must fail to compile with output matching the regex in its "// error: " line,
# with and without exceptions, which report errors differently.
set(compile_fail_tests
    member_template
    static_member
    c_variadic
    data_member
    nonstatic_options
    option_conflict
    two_options
    lookup_rule_conflict
    satisfies_invalid_trait
    destructor
    covariant_invalid_trait
    own_type_parameter
    base_member)

# Without exceptions, an invalid trait only makes satisfies false.
set(exceptions_only_tests
    satisfies_invalid_trait
    destructor
    covariant_invalid_trait)

foreach(name IN LISTS compile_fail_tests)
    set(source ${CMAKE_CURRENT_SOURCE_DIR}/${name}.cpp)
    # Re-run CMake when a file's expected message changes.
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${source})
    file(STRINGS ${source} expected REGEX "^// error: " LIMIT_COUNT 1)
    string(REPLACE "// error: " "" expected "${expected}")

    foreach(mode IN ITEMS "" no_exceptions)
        set(test compile_fail.${name})
        set(flags "")
        if(mode AND name IN_LIST exceptions_only_tests)
            continue()
        endif()
        if(mode)
            set(test ${test}.${mode})
            set(flags -fno-exceptions)
        endif()
        add_test(NAME ${test}
            COMMAND ${CMAKE_CXX_COMPILER} $<TARGET_PROPERTY:rjk_duck,INTERFACE_COMPILE_OPTIONS>
                ${flags} -I${PROJECT_SOURCE_DIR}/include -fsyntax-only ${source}
            COMMAND_EXPAND_LISTS)
        set_tests_properties(${test} PROPERTIES PASS_REGULAR_EXPRESSION "${expected}")
    endforeach()
endforeach()
