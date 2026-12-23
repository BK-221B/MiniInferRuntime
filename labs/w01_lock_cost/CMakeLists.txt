add_executable(w01_lock_cost
    lock_cost_bench.cpp
)

target_link_libraries(w01_lock_cost PRIVATE
    cppweek_project_options
)
