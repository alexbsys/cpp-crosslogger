// BSD family, Solaris and other unices: hooks for platform/posix/platform_posix.h
#ifndef LOGGER_PLATFORM_OS_UNIX_HEADER
#define LOGGER_PLATFORM_OS_UNIX_HEADER

#include <log/platform/api.h>
#include <log/platform/posix/elf_modules.h>

#include <pthread.h>
#include <stdio.h>
#include <unistd.h>

#if defined(LOG_PLATFORM_FREEBSD) || defined(LOG_PLATFORM_DRAGONFLYBSD)
#include <pthread_np.h>
#include <sys/sysctl.h>
#endif

namespace logging {
namespace detail {
inline namespace LOG_ABI_NAMESPACE {
namespace platform {
namespace os {

inline std::string executable_path() {
#if defined(LOG_PLATFORM_FREEBSD) || defined(LOG_PLATFORM_DRAGONFLYBSD)
  int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PATHNAME, -1};
  char path[4096];
  size_t size = sizeof(path);
  if (sysctl(mib, 4, path, &size, NULL, 0) == 0) return path;
#endif

#if defined(LOG_PLATFORM_SOLARIS)
  const char* link = "/proc/self/path/a.out";
#else
  const char* link = "/proc/curproc/file";
#endif
  char buf[4096];
  ssize_t len = readlink(link, buf, sizeof(buf) - 1);
  if (len <= 0) return std::string();
  buf[len] = 0;
  return buf;
}

inline unsigned long thread_id() {
#if defined(LOG_PLATFORM_FREEBSD) || defined(LOG_PLATFORM_DRAGONFLYBSD)
  return static_cast<unsigned long>(pthread_getthreadid_np());
#else
  return static_cast<unsigned long>(reinterpret_cast<uintptr_t>(pthread_self()));
#endif
}

inline void set_current_thread_name(const char* name) {
#if defined(LOG_PLATFORM_FREEBSD) || defined(LOG_PLATFORM_DRAGONFLYBSD)
  pthread_set_name_np(pthread_self(), name);
#else
  (void)name;
#endif
}

inline std::string temp_directory() { return P_tmpdir; }

inline bool query_page(intptr_t address, int& access) { return elf::query_page_from_proc(address, access); }

inline bool query_modules(std::list<module_entry_t>& modules) {
  return elf::query_modules(modules, executable_path());
}

inline bool in_main_program(const void* address) { return elf::in_main_program(address); }

inline void debug_output(const char* text) { fputs(text, stderr); }

}  // namespace os
}  // namespace platform
}  // namespace LOG_ABI_NAMESPACE
}  // namespace detail
}  // namespace logging

#endif /*LOGGER_PLATFORM_OS_UNIX_HEADER*/
