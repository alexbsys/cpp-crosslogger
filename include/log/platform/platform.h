// Selects the platform backend for platform/api.h. Include this header, not the
// backends directly.
#ifndef LOGGER_PLATFORM_HEADER
#define LOGGER_PLATFORM_HEADER

#include <log/platform/detect.h>
#include <log/platform/api.h>

#if defined(LOG_PLATFORM_WINDOWS)
#include <log/platform/windows/platform_windows.h>
#else

#if defined(LOG_PLATFORM_ANDROID)
#include <log/platform/android/os_android.h>
#elif defined(LOG_PLATFORM_MAC)
#include <log/platform/apple/os_apple.h>
#elif defined(LOG_PLATFORM_LINUX) || defined(LOG_PLATFORM_CYGWIN)
#include <log/platform/linux/os_linux.h>
#else
#include <log/platform/unix/os_unix.h>
#endif

#include <log/platform/posix/platform_posix.h>
#endif

#endif /*LOGGER_PLATFORM_HEADER*/
