
cmake_minimum_required(VERSION 3.10)

project(logger_host VERSION 0.0.0.1 LANGUAGES C CXX)

set (SOURCE_FILES
  logger_load_dll.c
  logger.cc)

# listed for IDEs only
file(GLOB_RECURSE LOGGER_LIB_HEADER_FILES
  "${CMAKE_CURRENT_LIST_DIR}/../../include/log/*.h"
  "${CMAKE_CURRENT_LIST_DIR}/../../include/log/*.hpp")

# Loader of logger_dll for LOG_USE_DLL clients; the library name defaults to
# the platform's (LOG_DLL_NAME in logger_load_dll.c). The C runtime follows
# CMAKE_MSVC_RUNTIME_LIBRARY of the consumer.
add_library(logger_host STATIC ${SOURCE_FILES} ${LOGGER_LIB_HEADER_FILES})

target_link_libraries(logger_host PUBLIC logger_interface)

target_include_directories(logger_host PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
)

# clients of logger_host talk to the DLL, their sources must see LOG_USE_DLL=1 too
target_compile_definitions(logger_host PUBLIC LOG_USE_DLL=1)

set_target_properties(logger_host PROPERTIES POSITION_INDEPENDENT_CODE ON)

install(TARGETS logger_host DESTINATION "${PROJECT_OUTPUT_DIR}")
