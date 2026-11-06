// Logger shared between an executable and its libraries (LOG_SHARED).
//
// lib_a is linked to the executable and logs from its static initialization,
// so it creates the logger before the executable runs any code. lib_b is
// loaded at run time, either as an ordinary module or as the owner.
#pragma once

#define LOG_ENABLED 1
#define LOG_SHARED 1
#define LOG_USE_SYSTEMINFO 0
#define LOG_USE_DLL 0
#define LOG_UNHANDLED_EXCEPTIONS 0
#define LOG_USE_MODULEDEFINITION 1
#ifndef LOG_MULTITHREADED
#define LOG_MULTITHREADED 0
#endif

#include <log/logger.h>
#include <log/plugins/logger_register_builtin_plugin.h>

#ifdef _WIN32
#define SHARED_TEST_EXPORT extern "C" __declspec(dllexport)
#else
#define SHARED_TEST_EXPORT extern "C" __attribute__((visibility("default")))
#endif

typedef logging::logger_interface* (*module_logger_fn)();
typedef void (*module_log_fn)(const char* text);

// Exported by both libraries with the a_ / b_ prefix.
//   <p>_logger()          - logger the module currently uses
//   <p>_initial_logger()  - logger the module used when it was initialized
//   <p>_log(text)         - LOG_INFO(text) from the module
SHARED_TEST_EXPORT logging::logger_interface* a_logger();
SHARED_TEST_EXPORT logging::logger_interface* a_initial_logger();
SHARED_TEST_EXPORT void a_log(const char* text);
