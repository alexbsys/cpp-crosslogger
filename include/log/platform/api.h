// Platform abstraction used by the platform-independent logger code.
//
// Every function here is implemented once per target in the backend headers:
//   platform/windows/platform_windows.h  Win32
//   platform/posix/platform_posix.h      shared POSIX part, completed by one of
//     platform/linux/os_linux.h          Linux, Cygwin
//     platform/android/os_android.h      Android
//     platform/apple/os_apple.h          macOS, iOS
//     platform/unix/os_unix.h            BSD family, Solaris, other unices
// platform/platform.h selects the backend. Code outside include/log/platform/
// must not test LOG_PLATFORM_* macros, it calls these functions instead.

#ifndef LOGGER_PLATFORM_API_HEADER
#define LOGGER_PLATFORM_API_HEADER

#include <log/platform/detect.h>

#include <stdint.h>
#include <time.h>

#include <list>
#include <string>
#include <vector>

namespace logging {
namespace detail {
inline namespace LOG_ABI_NAMESPACE {

/** Loaded binary (exe, dll, so, dylib) description. */
struct module_entry_t {
  std::string image_name;   // full path
  std::string module_name;  // file name
  intptr_t base_address;
  unsigned long size;
  std::string file_version;
  std::string product_version;
  std::string file_description;
  std::string company_name;
  unsigned long lang_id;

  module_entry_t() : base_address(0), size(0), lang_id(0) {}
};

namespace platform {

///////////////////////////// time and ids /////////////////////////////

/** Local wall clock time with milliseconds. */
inline void local_time(struct tm& out, int& millisec);

inline unsigned long process_id();

/** Kernel thread id, the value debuggers and system tools show. */
inline unsigned long thread_id();

/** Name of the calling thread as seen in debuggers, best effort. */
inline void set_current_thread_name(const char* name);

///////////////////////////// paths /////////////////////////////

inline char path_separator();

/** Full path of the process executable. */
inline std::string executable_path();

/** Full path of the binary that contains the address, executable path if unknown. */
inline std::string module_path(const void* address_in_module);

inline std::string current_directory();

/** Directory for temporary files. */
inline std::string temp_directory();

/** \return false if the variable is not set */
inline bool environment_variable(const char* name, std::string& value);

/**
 * \brief  Resolve a well known directory by config macro name: SYSTEMPATH, WINDOWSPATH,
 *         COMMONAPPDATA, USERAPPDATA, DESKTOPDIR.
 * \return false if the platform has no such directory
 */
inline bool special_directory(const std::string& macro_name, std::string& out);

///////////////////////////// files /////////////////////////////

/** mkdir -p */
inline void create_directories(const std::string& path);
inline void delete_file(const std::string& path);

/** Rename, replacing the destination. */
inline void move_file(const std::string& from, const std::string& to);

/** File names (without directory) in the directory. */
inline bool list_directory(const std::string& directory, std::vector<std::string>& names);

///////////////////////////// modules /////////////////////////////

/** All binaries loaded into the process. */
inline bool query_modules(std::list<module_entry_t>& modules);

/** The binary that contains the address, false if the address belongs to none. */
inline bool query_module(const void* address, module_entry_t& module);

///////////////////////////// shared page /////////////////////////////
// A small page at a fixed address is how independently linked copies of the
// logger (exe and dlls, possibly different versions) find each other.

enum page_access { kPageRead = 1, kPageWrite = 2, kPageExec = 4 };

/** \return false if nothing is mapped at the address, otherwise access is a page_access mask */
inline bool query_page(intptr_t address, int& access);

/** Map a zeroed read/write page exactly at the address, NULL if the address is taken. */
inline void* allocate_page_at(intptr_t address, size_t size);

inline bool free_page(void* address, size_t size);

///////////////////////////// lifetime /////////////////////////////

/**
 * \brief  Called from static destructors of the binary that contains module_address.
 * \return true if the whole process is exiting, false if only this binary is being
 *         unloaded (FreeLibrary/dlclose) while the rest of the process keeps running.
 */
inline bool module_teardown_is_process_exit(const void* module_address);

/**
 * \return true when other threads may already be gone during process-exit teardown
 *         (Windows kills them before DLL detach), so joining or waiting for them
 *         must be avoided.
 */
inline bool threads_may_be_dead_at_exit();

///////////////////////////// console /////////////////////////////

/** Write a complete line (with '\n') to stdout, colored by verbose level where supported. */
inline void console_write(int verb_level, const std::string& line);

/** Debugger output (OutputDebugString, logcat, ...), stderr when there is no such channel. */
inline void debug_output(const char* text);

///////////////////////////// registry /////////////////////////////

/**
 * \brief  Read string and DWORD values of a registry key and all its subkeys.
 * \param  key_path  "HKCU\\Software\\App\\Logging"; HKLM, HKCU, HKCR, HKU or full root names,
 *                   unknown roots mean HKCU
 * \param  values    pairs (name, value); names of nested values are "subkey:...:value"
 * \return false if there is no registry or the key does not exist
 */
inline bool read_registry_tree(const std::string& key_path,
                               std::vector<std::pair<std::string, std::string> >& values);

}  // namespace platform
}  // namespace LOG_ABI_NAMESPACE
}  // namespace detail
}  // namespace logging

#endif /*LOGGER_PLATFORM_API_HEADER*/
