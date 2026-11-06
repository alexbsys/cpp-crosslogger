// Process crash interception: unhandled SEH exceptions on Windows, fatal signals elsewhere.
#ifndef LOGGER_PLATFORM_CRASH_HEADER
#define LOGGER_PLATFORM_CRASH_HEADER

#include <log/platform/stacktrace.h>

#include <string>

namespace logging {
namespace detail {
inline namespace LOG_ABI_NAMESPACE {
namespace platform {

struct crash_info {
  std::string description;   // what happened, multi-line
  std::string stack_trace;   // symbolized stack of the crashed thread
  void* native_context;      // EXCEPTION_POINTERS* on Windows, ucontext_t* elsewhere
};

/** Called on the crashed thread. The previous handler runs after it returns. */
typedef void (*crash_callback)(const crash_info& crash);

/**
 * \brief  Install the process-wide crash hook. Previously installed handlers are kept
 *         and called after the callback.
 * \param  symbol_path  extra symbol search directories for the stack trace (Windows)
 */
inline void install_crash_handler(crash_callback callback, const std::string& symbol_path);

/** Restore the handlers that were active before install_crash_handler, unless someone replaced ours since. */
inline void uninstall_crash_handler();

/** Write a crash dump file where the platform has them (Windows minidump). */
inline bool crash_dump_supported();
inline bool write_crash_dump(const crash_info& crash, const std::string& file_path, std::string& error);

/** Terminate the process right away, optionally showing the message to the user. */
inline void terminate_after_crash(const std::string& message, bool show_message);

}  // namespace platform
}  // namespace LOG_ABI_NAMESPACE
}  // namespace detail
}  // namespace logging

#if defined(LOG_PLATFORM_WINDOWS)
#include <log/platform/windows/crash_windows.h>
#else
#include <log/platform/posix/crash_posix.h>
#endif

#endif /*LOGGER_PLATFORM_CRASH_HEADER*/
