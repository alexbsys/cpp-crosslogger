// Process, thread, time and file helpers used by the logger core and plugins.
// Thin wrappers over platform/api.h, kept for source compatibility.

#ifndef LOGGER_UTILS_HEADER
#define LOGGER_UTILS_HEADER

#include <log/logger_config.h>
#include <log/logger_pdetect.h>
#include <log/logger_sysinclib.h>
#include <log/platform/platform.h>

#include <string>

namespace logging {
namespace detail {

/** Address inside the binary that compiled this header; hidden so every exe/dll/so has its own. */
LOG_MODULE_LOCAL inline const void* this_module_anchor() {
  static const char anchor = 0;
  return &anchor;
}

class utils {
 public:
  /** Only the calling thread can be renamed on every platform, thread_id is ignored. */
  static void set_thread_name(unsigned long thread_id, const char* thread_name) {
    (void)thread_id;
    platform::set_current_thread_name(thread_name);
  }

  static void set_current_thread_name(const char* thread_name) {
    platform::set_current_thread_name(thread_name);
  }

  static struct tm get_time(int& millisec) {
    struct tm result;
    platform::local_time(result, millisec);
    return result;
  }

  static void create_directory_path(const std::string& path) { platform::create_directories(path); }

  static void delete_file(const std::string& path) { platform::delete_file(path); }

  static void move_file(const std::string& src_path, const std::string& dest_path) {
    platform::move_file(src_path, dest_path);
  }

  static std::string get_path_separator() { return std::string(1, platform::path_separator()); }

  /** Directory of the executable. */
  static std::string get_process_file_path() { return directory_of(platform::executable_path()); }

  /** Directory of the binary (exe, dll, so) this code is compiled into. */
  static std::string get_module_file_path() { return directory_of(module_path()); }

  /** Executable file name with extension. */
  static std::string get_process_full_file_name() { return file_name_of(platform::executable_path()); }

  /** File name with extension of the binary this code is compiled into. */
  static std::string get_module_full_file_name() { return file_name_of(module_path()); }

  /** Executable file name without extension. */
  static std::string get_process_file_name() { return strip_extension(get_process_full_file_name()); }

  /** File name without extension of the binary this code is compiled into. */
  static std::string get_module_file_name() { return strip_extension(get_module_full_file_name()); }

  static unsigned long get_process_id() { return platform::process_id(); }

  static unsigned long get_thread_id() { return platform::thread_id(); }

 private:
  static std::string module_path() { return platform::module_path(this_module_anchor()); }

  static size_t last_separator(const std::string& path) {
    // '/' is accepted on Windows too
    return path.find_last_of(platform::path_separator() == '/' ? "/" : "/\\");
  }

  static std::string directory_of(const std::string& path) {
    size_t pos = last_separator(path);
    return pos == std::string::npos ? std::string() : path.substr(0, pos);
  }

  static std::string file_name_of(const std::string& path) {
    size_t pos = last_separator(path);
    return pos == std::string::npos ? path : path.substr(pos + 1);
  }

  static std::string strip_extension(const std::string& file_name) {
    return file_name.substr(0, file_name.find_last_of('.'));
  }
};

}  // namespace detail
}  // namespace logging

#endif /*LOGGER_UTILS_HEADER*/
