// Compile-time logger configuration shared by all in-process test sources.
// CMake can override any switch (for example LOG_MULTITHREADED=1 for the
// multithreaded test binary), the values below are the defaults.
#pragma once

#ifndef LOG_ENABLED
#define LOG_ENABLED 1
#endif

#ifndef LOG_USE_SYSTEMINFO
#define LOG_USE_SYSTEMINFO 1
#endif

#ifndef LOG_USE_MODULEDEFINITION
#define LOG_USE_MODULEDEFINITION 1
#endif

#ifndef LOG_AUTO_DEBUGGING
#define LOG_AUTO_DEBUGGING 1
#endif

#ifndef LOG_UNHANDLED_EXCEPTIONS
#define LOG_UNHANDLED_EXCEPTIONS 0
#endif

#ifndef LOG_RTTI_ENABLED
#define LOG_RTTI_ENABLED 1
#endif

#ifndef LOG_SHARED
#define LOG_SHARED 0
#endif

#ifndef LOG_COMPILER_WARNINGS
#define LOG_COMPILER_WARNINGS 0
#endif

#ifndef LOG_USE_DLL
#define LOG_USE_DLL 0
#endif

#ifndef LOG_MULTITHREADED
#define LOG_MULTITHREADED 0
#endif

#ifndef LOG_CHECKED
#define LOG_CHECKED 1
#endif

#ifndef LOG_USE_MACRO_HEADER_CACHE
#define LOG_USE_MACRO_HEADER_CACHE 1
#endif
