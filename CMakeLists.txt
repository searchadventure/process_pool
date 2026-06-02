cmake_minimum_required(VERSION 3.10)
project(process_pool VERSION 1.0.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
option(BUILD_EXAMPLES "build example programs" ON)
option(BUILD_TESTS "build test programs" ON)
option(BUILD_BENCHMARK "build benchmark" OFF)
set(PROCESS_POOL_SOURCES
    src/process_pool.cpp
    src/worker.cpp
    src/master.cpp
    src/ipc_channel.cpp
    src/logger.cpp
    src/config.cpp
    src/daemon.cpp
)
add_library(process_pool STATIC ${PROCESS_POOL_SOURCES})
target_include_directories(process_pool PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_link_libraries(process_pool PUBLIC pthread rt)
if(BUILD_EXAMPLES)
    add_executable(simple_demo examples/simple_demo.cpp)
    target_link_libraries(simple_demo process_pool)
    add_executable(echo_server examples/echo_server.cpp)
    target_link_libraries(echo_server process_pool)
    add_executable(cpu_task_demo examples/cpu_task_demo.cpp)
    target_link_libraries(cpu_task_demo process_pool)
endif()
if(BUILD_TESTS)
    enable_testing()
    add_executable(test_process_pool tests/test_process_pool.cpp)
    target_link_libraries(test_process_pool process_pool)
    add_test(NAME test_process_pool COMMAND test_process_pool)
    add_executable(test_ipc_channel tests/test_ipc_channel.cpp)
    target_link_libraries(test_ipc_channel process_pool)
    add_test(NAME test_ipc_channel COMMAND test_ipc_channel)
    add_executable(test_logger tests/test_logger.cpp)
    target_link_libraries(test_logger process_pool)
    add_test(NAME test_logger COMMAND test_logger)
endif()
if(BUILD_BENCHMARK)
    add_executable(benchmark tests/benchmark.cpp)
    target_link_libraries(benchmark process_pool)
endif()
install(TARGETS process_pool
    ARCHIVE DESTINATION lib
    LIBRARY DESTINATION lib
)
install(DIRECTORY include/ DESTINATION include)
