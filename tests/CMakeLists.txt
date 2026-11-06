cmake_minimum_required(VERSION 3.10)

project(logger_tests VERSION 0.0.1.1 LANGUAGES C CXX)

if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW)
endif()

include(FetchContent)
FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/archive/5376968f6948923e2411081fd9372e71a59d8e77.zip
)

# For Windows: Prevent overriding the parent project's compiler/linker settings
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

set(CMAKE_CXX_STANDARD 14 CACHE STRING "v")
set(CMAKE_CXX_STANDARD_REQUIRED True)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Threads REQUIRED)

set(TEST_SUPPORT_SOURCES
  utils/cprintf.c
  utils/mem_checker.cc
  support/alloc_counter.cc
  support/test_support.cc
  support/test_main.cc
)

set(LOGGER_TEST_SOURCES
  unit/xprintf_test.cc
  unit/config_lookup_test.cc
  unit/platform_test.cc
  unit/core_test.cc
  unit/config_keys_test.cc
  logger/format_test.cc
  logger/verbose_test.cc
  logger/stream_command_test.cc
  logger/config_test.cc
  logger/config_api_test.cc
  logger/file_output_test.cc
  logger/plugin_storage_test.cc
  logger/threading_test.cc
  logger/crash_test.cc
  logger/lifetime_test.cc
  logger/tag_style_test.cc
)

function(add_logger_test name)
  add_executable(${name} ${TEST_SUPPORT_SOURCES} ${LOGGER_TEST_SOURCES})
  target_include_directories(${name} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../include")
  target_compile_definitions(${name} PRIVATE ${ARGN})
  target_link_libraries(${name} PRIVATE gtest Threads::Threads ${CMAKE_DL_LIBS})
  if(WIN32)
    # MSVC gets these from #pragma comment(lib) in the headers
    target_link_libraries(${name} PRIVATE dbghelp psapi version shlwapi shell32 advapi32 user32 ws2_32)
  endif()
  if(MSVC)
    target_compile_definitions(${name} PRIVATE _CRT_SECURE_NO_WARNINGS)
  else()
    target_compile_options(${name} PRIVATE -Wno-deprecated-declarations)
    if(NOT APPLE AND NOT WIN32)
      # symbol names in stack traces
      target_link_options(${name} PRIVATE -rdynamic)
    endif()
  endif()
  add_test(NAME ${name} COMMAND ${name} WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
endfunction()

enable_testing()

# In-process logger, records are written by the calling thread
add_logger_test(logger_tests LOG_MULTITHREADED=0)

# In-process logger with the background writer thread
add_logger_test(logger_tests_mt LOG_MULTITHREADED=1)

# Logger shared by an executable and its libraries (LOG_SHARED): lib_a is
# linked and logs before main(), lib_b is loaded at run time.
function(add_shared_module name type)
  if(type STREQUAL "EXECUTABLE")
    add_executable(${name} ${ARGN})
  else()
    add_library(${name} ${type} ${ARGN})
  endif()
  target_include_directories(${name} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../include")
  target_link_libraries(${name} PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
  set_target_properties(${name} PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
  if(WIN32)
    target_link_libraries(${name} PRIVATE dbghelp psapi version shlwapi shell32 advapi32 user32 ws2_32)
  endif()
  if(NOT MSVC)
    target_compile_options(${name} PRIVATE -Wno-deprecated-declarations)
  endif()
endfunction()

function(add_shared_scenario mt)
  set(sfx "")
  if(mt)
    set(sfx "_mt")
  endif()
  add_shared_module(shared_lib_a${sfx} SHARED shared/lib_a.cc)
  add_shared_module(shared_lib_b${sfx} MODULE shared/lib_b.cc)
  add_shared_module(shared_lib_b_owner${sfx} MODULE shared/lib_b.cc)
  target_compile_definitions(shared_lib_a${sfx} PRIVATE LOG_MULTITHREADED=${mt})
  target_compile_definitions(shared_lib_b${sfx} PRIVATE LOG_MULTITHREADED=${mt})
  target_compile_definitions(shared_lib_b_owner${sfx} PRIVATE LOG_MULTITHREADED=${mt} LIB_B_OWNER=1)

  foreach(scenario first_wins exe_owner lib_owner)
    set(exe shared_test_${scenario}${sfx})
    set(lib_b shared_lib_b${sfx})
    if(scenario STREQUAL "lib_owner")
      set(lib_b shared_lib_b_owner${sfx})
    endif()
    string(TOUPPER ${scenario} upper)
    add_shared_module(${exe} EXECUTABLE shared/shared_main.cc)
    target_link_libraries(${exe} PRIVATE shared_lib_a${sfx})
    add_dependencies(${exe} ${lib_b})
    target_compile_definitions(${exe} PRIVATE LOG_MULTITHREADED=${mt} SCENARIO_${upper}=1
      LIB_B_DIR="$<TARGET_FILE_DIR:${lib_b}>" LIB_B_FILE="$<TARGET_FILE_NAME:${lib_b}>")
    add_test(NAME ${exe} COMMAND ${exe} WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
  endforeach()
endfunction()

add_shared_scenario(0)
add_shared_scenario(1)

# Logger in the separate DLL (LOG_USE_DLL), reached through logger_load_dll.c
if(TARGET logger_dll)
  set(LOADER_SOURCE "${CMAKE_CURRENT_LIST_DIR}/../src/logger_host/logger_load_dll.c")

  add_shared_module(dll_client EXECUTABLE dll/dll_client_main.cc ${LOADER_SOURCE})
  target_compile_definitions(dll_client PRIVATE LOG_ENABLED=1 LOG_USE_DLL=1 DLL_EXPECT_LIBRARY=1)
  add_dependencies(dll_client logger_dll)
  add_custom_command(TARGET dll_client POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:logger_dll> $<TARGET_FILE_DIR:dll_client>)
  add_test(NAME dll_client COMMAND dll_client WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

  add_shared_module(dll_client_no_library EXECUTABLE dll/dll_client_main.cc ${LOADER_SOURCE})
  target_compile_definitions(dll_client_no_library PRIVATE LOG_ENABLED=1 LOG_USE_DLL=1 DLL_EXPECT_LIBRARY=0
    LOG_DLL_NAME="no_such_logger_library" LOG_DLL_ALT_NAMES="no_such_logger_library_either")
  add_test(NAME dll_client_no_library COMMAND dll_client_no_library WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
endif()

install(TARGETS logger_tests DESTINATION ../out)
