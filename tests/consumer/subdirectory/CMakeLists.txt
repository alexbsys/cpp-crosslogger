# crosslogger added with add_subdirectory, inproc mode
cmake_minimum_required(VERSION 3.10)
project(consumer_subdirectory C CXX)

set(CROSSLOGGER_DIR "${CMAKE_CURRENT_LIST_DIR}/../../.." CACHE PATH "crosslogger sources")
set(CPPCROSSLOGGER_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
set(CPPCROSSLOGGER_ENABLE_SAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory(${CROSSLOGGER_DIR} crosslogger)

add_executable(consumer ../main_inproc.cc)
target_link_libraries(consumer PRIVATE crosslogger::crosslogger)

add_executable(consumer_disabled ../main_disabled.cc)
target_link_libraries(consumer_disabled PRIVATE crosslogger::crosslogger)
target_compile_definitions(consumer_disabled PRIVATE LOG_ENABLED=0)

enable_testing()
add_test(NAME consumer COMMAND consumer)
add_test(NAME consumer_disabled COMMAND consumer_disabled)
