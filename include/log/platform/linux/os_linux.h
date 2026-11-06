// Linux (glibc, musl) and Cygwin hooks for platform/posix/platform_posix.h
#ifndef LOGGER_PLATFORM_OS_LINUX_HEADER
#define LOGGER_PLATFORM_OS_LINUX_HEADER

#include <log/platform/api.h>

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#if !defined(LOG_PLATFORM_CYGWIN)
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <log/platform/posix/elf_modules.h>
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

inline unsigned long thread_id() {
#if defined(LOG_PLATFORM_CYGWIN)
  return static_cast<unsigned long>(reinterpret_cast<uintptr_t>(pthread_self()));
#else
  return static_cast<unsigned long>(syscall(SYS_gettid));
#endif
}

inline void set_current_thread_name(const char* name) {
#if defined(LOG_PLATFORM_CYGWIN)
  pthread_setname_np(pthread_self(), name);
#else
  prctl(PR_SET_NAME, reinterpret_cast<unsigned long>(name), 0, 0, 0);
#endif
}

inline std::string temp_directory() { return P_tmpdir; }

#if defined(LOG_PLATFORM_CYGWIN)
inline bool query_page(intptr_t address, int& access) {
  (void)address;
  (void)access;
  return false;
}

inline bool query_modules(std::list<module_entry_t>& modules) {
  module_entry_t e;
  e.image_name = executable_path();
  e.module_name = e.image_name.substr(e.image_name.find_last_of('/') + 1);
  modules.push_back(e);
  return true;
}

inline bool in_main_program(const void* address) {
  (void)address;
  return false;
}
#else
inline bool query_page(intptr_t address, int& access) { return elf::query_page_from_proc(address, access); }

inline bool query_modules(std::list<module_entry_t>& modules) {
  return elf::query_modules(modules, executable_path());
}

inline bool in_main_program(const void* address) { return elf::in_main_program(address); }
#endif

inline void debug_output(const char* text) { fputs(text, stderr); }

}  // namespace os
}  // namespace platform
}  // namespace LOG_ABI_NAMESPACE
}  // namespace detail
}  // namespace logging

#endif /*LOGGER_PLATFORM_OS_LINUX_HEADER*/
