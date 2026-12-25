# W1 有界队列关闭测试（输出到 _artifacts/bin/<preset>/queue_test，默认附带 5 秒外部超时）
add_executable(queue_test
    w01_queue_test.cpp
)

target_link_libraries(queue_test PRIVATE
    cppweek_src_headers
)

cppweek_add_test(w01.queue_test queue_test 5)
