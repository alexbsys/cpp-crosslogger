
cmake_minimum_required(VERSION 3.10)
project(cpp-crosslogger VERSION 3.0.0 LANGUAGES C CXX)

option(CPPCROSSLOGGER_ENABLE_TESTS "Build tests" ON)
option(CPPCROSSLOGGER_ENABLE_SAMPLES "Build examples" ON)
option(CPPCROSSLOGGER_ENABLE_SHARED "Shared library support" ON)

# How code linked with crosslogger::crosslogger gets the logger:
#   inproc - header-only, the logger is compiled into every module (DEFINE_LOGGER
#            once per exe/dll); with CROSSLOGGER_SHARED the modules of a process
#            find and use one logger instance
#   dll    - the logger lives in logger_dll, modules reach it through the
#            loader in logger_host; logger_dll has to be shipped next to the exe
set(CROSSLOGGER_MODE "inproc" CACHE STRING "Logger integration: inproc or dll")
set_property(CACHE CROSSLOGGER_MODE PROPERTY STRINGS inproc dll)
if(APPLE)
  set(crosslogger_shared_default OFF)  # iOS static builds
else()
  set(crosslogger_shared_default ON)
endif()
option(CROSSLOGGER_SHARED "inproc: one logger instance shared by all modules of a process" ${crosslogger_shared_default})
option(CROSSLOGGER_MULTITHREADED "Records are written by a background thread" ON)

find_package(Threads REQUIRED)

# Header-only part: include path, C++14 and the system libraries the logger needs.
add_library(logger_interface INTERFACE)
target_include_directories(logger_interface INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_compile_features(logger_interface INTERFACE cxx_std_14)
target_link_libraries(logger_interface INTERFACE Threads::Threads ${CMAKE_DL_LIBS})
if(WIN32 AND NOT MSVC)
  # MSVC gets these from #pragma comment(lib) in the headers
  target_link_libraries(logger_interface INTERFACE dbghelp psapi version shlwapi shell32 advapi32 user32 ws2_32)
endif()

add_subdirectory(src/logger_host)
if(CPPCROSSLOGGER_ENABLE_SHARED)
  add_subdirectory(src/logger_dll)
endif()

# The target to link: crosslogger::crosslogger. Its definitions are INTERFACE,
# so every source of the consumer sees the same configuration.
add_library(crosslogger INTERFACE)
add_library(crosslogger::crosslogger ALIAS crosslogger)
target_link_libraries(crosslogger INTERFACE logger_interface)
target_compile_definitions(crosslogger INTERFACE
  LOG_MULTITHREADED=$<BOOL:${CROSSLOGGER_MULTITHREADED}>)
if(CROSSLOGGER_MODE STREQUAL "dll")
  target_link_libraries(crosslogger INTERFACE logger_host)
  target_compile_definitions(crosslogger INTERFACE LOG_USE_DLL=1)
elseif(CROSSLOGGER_MODE STREQUAL "inproc")
  target_compile_definitions(crosslogger INTERFACE LOG_USE_DLL=0 LOG_SHARED=$<BOOL:${CROSSLOGGER_SHARED}>)
else()
  message(FATAL_ERROR "CROSSLOGGER_MODE must be inproc or dll, not '${CROSSLOGGER_MODE}'")
endif()

if(CPPCROSSLOGGER_ENABLE_SAMPLES)
  add_subdirectory(examples)
endif()

if(CPPCROSSLOGGER_ENABLE_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

# find_package(crosslogger) support for the header-only inproc mode
include(GNUInstallDirs)
install(DIRECTORY include/log DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
if(CROSSLOGGER_MODE STREQUAL "inproc")
  install(TARGETS crosslogger logger_interface EXPORT crosslogger-targets)
  install(EXPORT crosslogger-targets NAMESPACE crosslogger:: FILE crosslogger-targets.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/crosslogger)
  install(FILES cmake/crosslogger-config.cmake DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/crosslogger)
endif()
