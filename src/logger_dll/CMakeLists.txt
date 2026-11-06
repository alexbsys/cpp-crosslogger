
cmake_minimum_required(VERSION 3.10)

project(logger_dll VERSION 0.0.0.1 LANGUAGES C CXX)

set (SOURCE_FILES
  logger_dll_win.cc
  logger_dll.def
  "${CMAKE_CURRENT_SOURCE_DIR}/../logger_host/logger.cc"
)

# The logger for LOG_USE_DLL clients (see logger_host). The C runtime follows
# CMAKE_MSVC_RUNTIME_LIBRARY.
add_library(logger_dll SHARED ${SOURCE_FILES})

target_link_libraries(logger_dll PRIVATE logger_interface)
target_include_directories(logger_dll PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(logger_dll PRIVATE LOGGERDLL_LIBRARY=1 LOG_THIS_IS_DLL=1 LOG_USE_DLL=1)

if(MSVC)
  set_target_properties(logger_dll PROPERTIES LINK_FLAGS "/DEF:${CMAKE_CURRENT_SOURCE_DIR}\\logger_dll.def")
endif()

set_target_properties(logger_dll PROPERTIES POSITION_INDEPENDENT_CODE ON)

set_source_files_properties(logger_dll.def PROPERTIES HEADER_FILE_ONLY TRUE)
install(TARGETS logger_dll DESTINATION "${PROJECT_OUTPUT_DIR}")
