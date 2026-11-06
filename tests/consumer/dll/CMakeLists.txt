# crosslogger added with add_subdirectory, dll mode
cmake_minimum_required(VERSION 3.10)
project(consumer_dll C CXX)

set(CROSSLOGGER_DIR "${CMAKE_CURRENT_LIST_DIR}/../../.." CACHE PATH "crosslogger sources")
set(CPPCROSSLOGGER_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
set(CPPCROSSLOGGER_ENABLE_SAMPLES OFF CACHE BOOL "" FORCE)
set(CROSSLOGGER_MODE dll CACHE STRING "" FORCE)
add_subdirectory(${CROSSLOGGER_DIR} crosslogger)

add_executable(consumer_dll ../main_dll.cc)
target_link_libraries(consumer_dll PRIVATE crosslogger::crosslogger)
add_dependencies(consumer_dll logger_dll)
add_custom_command(TARGET consumer_dll POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:logger_dll> $<TARGET_FILE_DIR:consumer_dll>)

enable_testing()
add_test(NAME consumer_dll COMMAND consumer_dll)
