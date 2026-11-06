// Android hooks for platform/posix/platform_posix.h
#ifndef LOGGER_PLATFORM_OS_ANDROID_HEADER
#define LOGGER_PLATFORM_OS_ANDROID_HEADER

#include <log/platform/api.h>
#include <log/platform/posix/elf_modules.h>

#include <android/log.h>
#include <pthread.h>
#include <sys/prctl.h>
#include <unistd.h>

#ifndef LOG_ANDROID_DEFAULT_LOG_PATH
#define LOG_ANDROID_DEFAULT_LOG_PATH "/data/local/tmp"
#endif

namespace logging {
namespace detail {
inline namespace LOG_ABI_NAMESPACE {
namespace platform {
namespace os {

inline std::string executable_path() {
  char path[4096];
  ssize_t len = readlink("/proc/self/exe", path, sizeof(path) - 1);
  if (len <= 0) return std::string();
  path[len] = 0;
  return path;
}

inline unsigned long thread_id() { return static_cast<unsigned long>(gettid()); }

inline void set_current_thread_name(const char* name) {
  prctl(PR_SET_NAME, reinterpret_cast<unsigned long>(name), 0, 0, 0);
}

inline std::string temp_directory() { return LOG_ANDROID_DEFAULT_LOG_PATH; }

inline bool query_page(intptr_t address, int& access) { return elf::query_page_from_proc(address, access); }

inline bool query_modules(std::list<module_entry_t>& modules) {
  return elf::query_modules(modules, executable_path());
}

inline bool in_main_program(const void* address) { return elf::in_main_program(address); }

inline void debug_output(const char* text) { __android_log_write(ANDROID_LOG_INFO, "LOGGER", text); }

}  // namespace os
}  // namespace platform
}  // namespace LOG_ABI_NAMESPACE
}  // namespace detail
}  // namespace logging

#endif /*LOGGER_PLATFORM_OS_ANDROID_HEADER*/
