// Call stack capture and symbolization. Separate from platform.h because it pulls
// in debugging libraries (dbghelp, libunwind, cxxabi) that only LOG_AUTO_DEBUGGING needs.
#ifndef LOGGER_PLATFORM_STACKTRACE_HEADER
#define LOGGER_PLATFORM_STACKTRACE_HEADER

#include <log/platform/platform.h>

#include <string>

namespace logging {
namespace detail {
inline namespace LOG_ABI_NAMESPACE {
namespace platform {

/**
 * \brief  Symbolized call stack of the calling thread, one frame per line.
 * \param  skip_frames  frames to omit above the caller of this function
 * \param  symbol_path  extra symbol (PDB) search directories, Windows only
 */
inline std::string current_stack_trace(int skip_frames, const std::string& symbol_path);

/**
 * \brief  Symbolized stack described by a saved CPU context (Windows CONTEXT).
 * \return empty where the platform has no such contexts
 */
inline std::string context_stack_trace(const void* context, int skip_frames, const std::string& symbol_path);

/** Name of a Windows exception code (EXCEPTION_ACCESS_VIOLATION, ...), empty elsewhere. */
inline const char* exception_code_text(unsigned long code);

}  // namespace platform
}  // namespace LOG_ABI_NAMESPACE
}  // namespace detail
}  // namespace logging

#if defined(LOG_PLATFORM_WINDOWS)
#include <log/platform/windows/stacktrace_windows.h>
#else
#include <log/platform/posix/stacktrace_posix.h>
#endif

#endif /*LOGGER_PLATFORM_STACKTRACE_HEADER*/
