// POSIX implementation of platform/api.h.
// The OS header included before this one (os_linux.h, os_apple.h, ...) provides
// the namespace platform::os hooks:
//   std::string executable_path();
//   unsigned long thread_id();
//   void set_current_thread_name(const char* name);
//   std::string temp_directory();
//   bool query_page(intptr_t address, int& access);
//   bool query_modules(std::list<module_entry_t>& modules);
//   bool in_main_program(const void* address);
//   void debug_output(const char* text);
#ifndef LOGGER_PLATFORM_POSIX_HEADER
#define LOGGER_PLATFORM_POSIX_HEADER

#include <log/platform/api.h>

#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

namespace logging {
namespace detail {
inline namespace LOG_ABI_NAMESPACE {
namespace platform {

inline void local_time(struct tm& out, int& millisec) {
  struct timeval tv;
  gettimeofday(&tv, NULL);
  time_t seconds = tv.tv_sec;
  localtime_r(&seconds, &out);
  millisec = static_cast<int>(tv.tv_usec / 1000);
}

inline unsigned long process_id() { return static_cast<unsigned long>(getpid()); }

inline unsigned long thread_id() { return os::thread_id(); }

inline void set_current_thread_name(const char* name) {
  if (name) os::set_current_thread_name(name);
}

inline char path_separator() { return '/'; }

inline std::string executable_path() { return os::executable_path(); }

inline std::string module_path(const void* address_in_module) {
  if (os::in_main_program(address_in_module)) return executable_path();

  Dl_info info;
  if (!dladdr(address_in_module, &info) || !info.dli_fname || !*info.dli_fname) return executable_path();

  if (info.dli_fname[0] == '/') return info.dli_fname;

  // a library opened by a relative path
  char resolved[PATH_MAX];
  if (realpath(info.dli_fname, resolved)) return resolved;
  return info.dli_fname;
}

inline std::string current_directory() {
  char dir[PATH_MAX];
  if (!getcwd(dir, sizeof(dir))) return std::string();
  return dir;
}

inline std::string temp_directory() { return os::temp_directory(); }

inline bool special_directory(const std::string& macro_name, std::string& out) {
  (void)macro_name;
  (void)out;
  return false;
}

inline void create_directories(const std::string& path) {
  if (path.empty()) return;

  std::string current;
  for (size_t i = 0; i <= path.size(); i++) {
    if (i == path.size() || path[i] == '/') {
      if (!current.empty()) {
        struct stat st;
        if (stat(current.c_str(), &st) != 0) mkdir(current.c_str(), 0777);
      }
    }
    if (i < path.size()) current += path[i];
  }
}

inline void delete_file(const std::string& path) { unlink(path.c_str()); }

inline void move_file(const std::string& from, const std::string& to) { rename(from.c_str(), to.c_str()); }

inline bool list_directory(const std::string& directory, std::vector<std::string>& names) {
  names.clear();
  DIR* dir = opendir(directory.empty() ? "." : directory.c_str());
  if (!dir) return false;

  struct dirent* entry = NULL;
  while ((entry = readdir(dir)) != NULL) {
    if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, "..")) continue;
    names.push_back(entry->d_name);
  }
  closedir(dir);
  return true;
}

inline bool query_modules(std::list<module_entry_t>& modules) {
  modules.clear();
  return os::query_modules(modules);
}

inline bool query_module(const void* address, module_entry_t& module) {
  Dl_info info;
  if (!dladdr(address, &info)) return false;

  std::string path = module_path(address);
  intptr_t addr = reinterpret_cast<intptr_t>(address);

  std::list<module_entry_t> modules;
  os::query_modules(modules);
  for (std::list<module_entry_t>::const_iterator it = modules.begin(); it != modules.end(); ++it) {
    if (it->image_name == path || (addr >= it->base_address && addr < it->base_address + (intptr_t)it->size)) {
      module = *it;
      return true;
    }
  }

  module = module_entry_t();
  module.image_name = path;
  module.module_name = path.substr(path.find_last_of('/') + 1);
  module.base_address = reinterpret_cast<intptr_t>(info.dli_fbase);
  return true;
}

inline bool query_page(intptr_t address, int& access) { return os::query_page(address, access); }

inline void* allocate_page_at(intptr_t address, size_t size) {
  // The candidate addresses are fixed and low, so a process may keep something
  // of its own there. On Android the runtime's java heap starts at 0x2000000 and
  // covers every candidate: replacing one page splits the heap and the collector
  // aborts the process. The address is only ever a hint here: the kernel keeps
  // existing mappings and returns another address, which is then given back.
  int flags = MAP_PRIVATE | MAP_ANONYMOUS;
#ifdef MAP_FIXED_NOREPLACE
  flags |= MAP_FIXED_NOREPLACE;
#endif

  void* page = mmap(reinterpret_cast<void*>(address), size, PROT_READ | PROT_WRITE, flags, -1, 0);
  if (page == MAP_FAILED) return NULL;

  if (page != reinterpret_cast<void*>(address)) {
    munmap(page, size);
    return NULL;
  }
  return page;
}

inline bool free_page(void* address, size_t size) { return munmap(address, size) == 0; }

inline bool module_teardown_is_process_exit(const void* module_address) {
  // There is no reliable way to tell exit() from dlclose() here. glibc never
  // unloads libraries with C++ inline statics (STB_GNU_UNIQUE), so treating
  // teardown as exit is right in practice: the logger is flushed and retired,
  // modules that keep logging after that get the dummy logger.
  (void)module_address;
  return true;
}

inline bool threads_may_be_dead_at_exit() { return false; }

inline void console_write(int verb_level, const std::string& line) {
  static int use_colors = -1;
  if (use_colors < 0) {
    const char* term = getenv("TERM");
    use_colors = (isatty(STDOUT_FILENO) && term && strcmp(term, "dumb") != 0) ? 1 : 0;
  }

  const char* color = NULL;
  if (use_colors) {
    switch (verb_level) {
      case 1: color = "\x1b[1;31m"; break;  // fatal
      case 2: color = "\x1b[31m"; break;    // error
      case 4: color = "\x1b[33m"; break;    // warning
      case 16: color = "\x1b[32m"; break;   // debug
      default: break;
    }
  }

  if (color) {
    // keep the trailing newline outside the colored part
    size_t text_len = line.size();
    if (text_len && line[text_len - 1] == '\n') text_len--;
    fprintf(stdout, "%s%.*s\x1b[0m%s", color, static_cast<int>(text_len), line.c_str(),
            text_len < line.size() ? "\n" : "");
  } else {
    fputs(line.c_str(), stdout);
  }
}

inline void debug_output(const char* text) {
  if (text) os::debug_output(text);
}

inline bool environment_variable(const char* name, std::string& value) {
  const char* found = name ? getenv(name) : NULL;
  if (!found) return false;
  value = found;
  return true;
}

inline bool read_registry_tree(const std::string& key_path,
                               std::vector<std::pair<std::string, std::string> >& values) {
  (void)key_path, (void)values;
  return false;
}

}  // namespace platform
}  // namespace LOG_ABI_NAMESPACE
}  // namespace detail
}  // namespace logging

#endif /*LOGGER_PLATFORM_POSIX_HEADER*/
