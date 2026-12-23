cmake_minimum_required(VERSION 3.22)

project(CPPWeeK
    VERSION 0.3.0
    DESCRIPTION "12-Week C++20 Concurrency & Inference Service Practice (V3)"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# 所有编译产物与可执行文件全部隔离输出到 _artifacts/，源码树保持绝对干净
if(NOT DEFINED MINI_INFER_PRESET_NAME)
    set(MINI_INFER_PRESET_NAME "default")
endif()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/_artifacts/bin/${MINI_INFER_PRESET_NAME}")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

# 统一告警与 Sanitizer 接口（对齐 V3 要求：C++20、-g -O1 -fno-omit-frame-pointer、ASan/TSan 分开构建）
add_library(cppweek_project_options INTERFACE)
target_compile_options(cppweek_project_options INTERFACE
    -Wall
    -Wextra
    -Wpedantic
    -Wconversion
    -Wsign-conversion
    -fno-omit-frame-pointer
)

option(MINI_INFER_ENABLE_ASAN "Enable AddressSanitizer + UndefinedBehaviorSanitizer" OFF)
option(MINI_INFER_ENABLE_TSAN "Enable ThreadSanitizer" OFF)

if(MINI_INFER_ENABLE_ASAN AND MINI_INFER_ENABLE_TSAN)
    message(FATAL_ERROR "ASan and TSan cannot be enabled simultaneously.")
endif()

if(MINI_INFER_ENABLE_ASAN)
    target_compile_options(cppweek_project_options INTERFACE -fsanitize=address,undefined)
    target_link_options(cppweek_project_options INTERFACE -fsanitize=address,undefined)
endif()

if(MINI_INFER_ENABLE_TSAN)
    target_compile_options(cppweek_project_options INTERFACE -fsanitize=thread)
    target_link_options(cppweek_project_options INTERFACE -fsanitize=thread)
endif()

find_package(Threads REQUIRED)
target_link_libraries(cppweek_project_options INTERFACE Threads::Threads)

enable_testing()

# 统一测试注册：默认附带 5 秒外部超时（超时即判失败），且 TSan 下自动用 setarch -R 规避 Linux 6.8 ASLR 冲突
function(cppweek_add_test TEST_NAME TEST_TARGET)
    set(TEST_TIMEOUT 5)
    if(ARGC GREATER 2)
        set(TEST_TIMEOUT "${ARGV2}")
    endif()

    if(MINI_INFER_ENABLE_TSAN AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
        find_program(SETARCH_EXECUTABLE setarch)
        if(SETARCH_EXECUTABLE)
            add_test(NAME ${TEST_NAME}
                COMMAND ${SETARCH_EXECUTABLE} ${CMAKE_HOST_SYSTEM_PROCESSOR} -R $<TARGET_FILE:${TEST_TARGET}>
            )
        else()
            add_test(NAME ${TEST_NAME} COMMAND $<TARGET_FILE:${TEST_TARGET}>)
        endif()
    else()
        add_test(NAME ${TEST_NAME} COMMAND $<TARGET_FILE:${TEST_TARGET}>)
    endif()

    set_tests_properties(${TEST_NAME} PROPERTIES TIMEOUT ${TEST_TIMEOUT})
endfunction()

# 你亲手实现的 C++20 核心代码与测试（初始为空，不预写答案）
add_subdirectory(src)
add_subdirectory(tests)

# 工具链健康检查与早期独立微基准
add_subdirectory(labs)
