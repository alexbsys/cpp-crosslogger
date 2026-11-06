// Host description for the system information dump (LogSysInfo).
#ifndef LOGGER_PLATFORM_SYSINFO_HEADER
#define LOGGER_PLATFORM_SYSINFO_HEADER

#include <log/platform/platform.h>

#include <string>

namespace logging {
namespace detail {
inline namespace LOG_ABI_NAMESPACE {
namespace platform {

/** "Label: value\n" lines about the OS, processor and uptime. */
inline std::string os_description();

inline std::string host_name();
inline std::string user_name();

/** SID on Windows, uid:gid elsewhere. */
inline std::string user_id();

/** Multi-line memory summary, empty if unknown. */
inline std::string memory_status();

}  // namespace platform
}  // namespace LOG_ABI_NAMESPACE
}  // namespace detail
}  // namespace logging

#if defined(LOG_PLATFORM_WINDOWS)
#include <log/platform/windows/sysinfo_windows.h>
#else
#include <log/platform/posix/sysinfo_posix.h>
#endif

#endif /*LOGGER_PLATFORM_SYSINFO_HEADER*/
