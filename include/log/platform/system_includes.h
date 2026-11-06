// Operating system headers that logger_sysinclib.h has always made visible to
// code including the logger. The logger itself includes what it needs in the
// backend headers; this set stays for code that relies on it.
#ifndef LOGGER_PLATFORM_SYSTEM_INCLUDES_HEADER
#define LOGGER_PLATFORM_SYSTEM_INCLUDES_HEADER

#include <log/logger_config.h>
#include <log/platform/detect.h>

#include <sys/types.h>
#ifndef LOG_PLATFORM_ANDROID
#include <sys/timeb.h>
#endif /*LOG_PLATFORM_ANDROID*/

#ifdef LOG_PLATFORM_WINDOWS
#include <windows.h>
#include <sddl.h>
#include <shlwapi.h>
#include <shlobj.h>
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "user32.lib")

#if LOG_USE_MODULEDEFINITION
#include <psapi.h>
#pragma comment(lib, "psapi.lib")
#pragma comment(lib, "version.lib")
#endif  // LOG_USE_MODULEDEFINITION

#if LOG_AUTO_DEBUGGING
#include <dbghelp.h>
#pragma comment(lib, "dbghelp.lib")
#endif  // LOG_AUTO_DEBUGGING

#else  // LOG_PLATFORM_WINDOWS

#ifdef LOG_HAVE_UNISTD_H
#include <unistd.h>
#endif  // LOG_HAVE_UNISTD_H

#include <dirent.h>
#include <errno.h>
#include <fnmatch.h>
#include <sys/stat.h>
#include <sys/time.h>

#ifdef LOG_HAVE_SYS_SYSCALL_H
#include <sys/syscall.h>
#endif  // LOG_HAVE_SYS_SYSCALL_H

#if LOG_MULTITHREADED && defined(LOG_HAVE_PTHREAD)
#include <pthread.h>
#endif  // LOG_MULTITHREADED && defined(LOG_HAVE_PTHREAD)

#ifdef LOG_PLATFORM_MAC
#include <mach-o/dyld.h>
#include <mach-o/dyld_images.h>
#endif  // LOG_PLATFORM_MAC

#if LOG_USE_SYSTEMINFO
#ifdef LOG_HAVE_SYS_UTSNAME_H
#include <sys/utsname.h>
#endif  // LOG_HAVE_SYS_UTSNAME_H

#ifdef LOG_HAVE_PWD_H
#include <pwd.h>
#endif  // LOG_HAVE_PWD_H

#ifdef LOG_HAVE_SYS_SYSINFO_H
#include <sys/sysinfo.h>
#endif  // LOG_HAVE_SYS_SYSINFO_H
#endif  // LOG_USE_SYSTEMINFO

#if LOG_USE_MODULEDEFINITION
#include <dlfcn.h>
#ifndef LOG_PLATFORM_MAC
#include <link.h>
#endif  // LOG_PLATFORM_MAC
#endif  // LOG_USE_MODULEDEFINITION

#if LOG_AUTO_DEBUGGING
#include <cxxabi.h>
#include <unwind.h>
#endif  // LOG_AUTO_DEBUGGING

#if LOG_UNHANDLED_EXCEPTIONS
#include <signal.h>
#endif  // LOG_UNHANDLED_EXCEPTIONS

#endif  // LOG_PLATFORM_WINDOWS

#if LOG_ANDROID_SYSLOG
#include <android/log.h>
#endif  // LOG_ANDROID_SYSLOG

#endif /*LOGGER_PLATFORM_SYSTEM_INCLUDES_HEADER*/
