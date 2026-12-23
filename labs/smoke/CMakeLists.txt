add_executable(test_toolchain_smoke
    test_toolchain_smoke.cpp
)

target_link_libraries(test_toolchain_smoke PRIVATE
    cppweek_project_options
)

cppweek_add_test(toolchain.smoke test_toolchain_smoke 5)
