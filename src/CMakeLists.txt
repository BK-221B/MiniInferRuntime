# 你亲手写的 V3 核心程序挂载处（不预写实现，写完源码后取消注释或新增目标即可）
#
# 示例 1：W3-W5 离线逐轮回放器（输出到 _artifacts/bin/<preset>/replay）
# add_executable(replay
#     replay/main.cpp
# )
# target_include_directories(replay PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
# target_link_libraries(replay PRIVATE cppweek_project_options)
#
# 示例 2：公共头文件接口（供 src/ 与 tests/ 共享）
add_library(cppweek_src_headers INTERFACE)
target_include_directories(cppweek_src_headers INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cppweek_src_headers INTERFACE cppweek_project_options)
