// Win32 implementation of platform/api.h
#ifndef LOGGER_PLATFORM_WINDOWS_HEADER
#define LOGGER_PLATFORM_WINDOWS_HEADER

#include <log/platform/api.h>

#include <windows.h>
#include <shlobj.h>
#include <psapi.h>

#include <stdio.h>
#include <string.h>

#ifdef LOG_COMPILER_MSVC
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "psapi.lib")
#pragma comment(lib, "version.lib")
#endif /*LOG_COMPILER_MSVC*/

namespace logging {
namespace detail {
inline namespace LOG_ABI_NAMESPACE {
namespace platform {

namespace win {

inline std::string module_file_name(HMODULE module) {
  char file_name[MAX_PATH + 1];
  DWORD len = GetModuleFileNameA(module, file_name, MAX_PATH);
  if (len == 0 || len > MAX_PATH) return std::string();
  file_name[len] = 0;
  return file_name;
}

inline HMODULE module_by_address(const void* address) {
  HMODULE module = NULL;
  if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                          reinterpret_cast<LPCSTR>(address), &module))
    return NULL;
  return module;
}

inline std::string folder_path(int csidl) {
  char path[MAX_PATH + 1];
  path[0] = 0;
  if (FAILED(SHGetFolderPathA(NULL, csidl, NULL, SHGFP_TYPE_CURRENT, path))) return std::string();
  return path;
}

inline bool query_version_info(HMODULE module, module_entry_t& e) {
  std::string file_name = module_file_name(module);
  if (file_name.empty()) return false;

  DWORD dummy = 0;
  DWORD info_size = GetFileVersionInfoSizeA(file_name.c_str(), &dummy);
  if (info_size == 0) return false;

  std::vector<char> data(info_size);
  if (!GetFileVersionInfoA(file_name.c_str(), 0, info_size, &data[0])) return false;

  LPVOID value = NULL;
  UINT value_len = 0;
  if (!VerQueryValueA(&data[0], "\\VarFileInfo\\Translation", &value, &value_len) || value_len != 4) return false;

  DWORD lang = 0;
  memcpy(&lang, value, 4);
  e.lang_id = lang;

  char prefix[64];
  snprintf(prefix, sizeof(prefix), "\\StringFileInfo\\%02X%02X%02X%02X\\", (unsigned)((lang & 0xff00) >> 8), (unsigned)(lang & 0xff),
          (unsigned)((lang & 0xff000000) >> 24), (unsigned)((lang & 0xff0000) >> 16));

  struct {
    const char* name;
    std::string* out;
  } fields[] = {{"FileVersion", &e.file_version},
                {"FileDescription", &e.file_description},
                {"ProductVersion", &e.product_version},
                {"CompanyName", &e.company_name}};

  for (size_t i = 0; i < sizeof(fields) / sizeof(fields[0]); i++) {
    std::string entry = std::string(prefix) + fields[i].name;
    if (VerQueryValueA(&data[0], entry.c_str(), &value, &value_len) && value_len)
      *fields[i].out = static_cast<const char*>(value);
  }
  return true;
}

}  // namespace win

inline void local_time(struct tm& out, int& millisec) {
  SYSTEMTIME st;
  GetLocalTime(&st);
  memset(&out, 0, sizeof(out));
  out.tm_year = st.wYear - 1900;
  out.tm_mon = st.wMonth - 1;
  out.tm_mday = st.wDay;
  out.tm_wday = st.wDayOfWeek;
  out.tm_hour = st.wHour;
  out.tm_min = st.wMinute;
  out.tm_sec = st.wSecond;
  out.tm_isdst = -1;
  millisec = st.wMilliseconds;
}

inline unsigned long process_id() { return GetCurrentProcessId(); }

inline unsigned long thread_id() { return GetCurrentThreadId(); }

inline void set_current_thread_name(const char* name) {
  if (!name) return;
  // Windows 10 1607+, resolved at run time to keep older systems working
  typedef HRESULT(WINAPI * set_thread_description_fn)(HANDLE, PCWSTR);
  HMODULE kernel = GetModuleHandleA("kernel32.dll");
  set_thread_description_fn set_description =
      kernel ? reinterpret_cast<set_thread_description_fn>(
                   reinterpret_cast<void*>(GetProcAddress(kernel, "SetThreadDescription")))
             : NULL;
  if (!set_description) return;

  wchar_t wide[256];
  int len = MultiByteToWideChar(CP_UTF8, 0, name, -1, wide, 256);
  if (len <= 0) return;
  wide[255] = 0;
  set_description(GetCurrentThread(), wide);
}

inline char path_separator() { return '\\'; }

inline std::string executable_path() { return win::module_file_name(NULL); }

inline std::string module_path(const void* address_in_module) {
  HMODULE module = win::module_by_address(address_in_module);
  std::string path = module ? win::module_file_name(module) : std::string();
  return path.empty() ? executable_path() : path;
}

inline std::string current_directory() {
  char dir[MAX_PATH + 1];
  DWORD len = GetCurrentDirectoryA(MAX_PATH, dir);
  if (len == 0 || len > MAX_PATH) return std::string();
  return dir;
}

inline std::string temp_directory() {
  char dir[MAX_PATH + 1];
  DWORD len = GetTempPathA(MAX_PATH, dir);
  if (len == 0 || len > MAX_PATH) return std::string();
  return dir;
}

inline bool special_directory(const std::string& macro_name, std::string& out) {
  char dir[MAX_PATH + 1];
  dir[0] = 0;

  if (macro_name == "SYSTEMPATH") {
    UINT len = GetSystemDirectoryA(dir, MAX_PATH);
    if (len == 0 || len > MAX_PATH) return false;
    out = dir;
    return true;
  }

  if (macro_name == "WINDOWSPATH") {
    UINT len = GetWindowsDirectoryA(dir, MAX_PATH);
    if (len == 0 || len > MAX_PATH) return false;
    out = dir;
    return true;
  }

  int csidl = -1;
  if (macro_name == "COMMONAPPDATA") csidl = CSIDL_COMMON_APPDATA;
  if (macro_name == "USERAPPDATA") csidl = CSIDL_APPDATA;
  if (macro_name == "DESKTOPDIR") csidl = CSIDL_DESKTOPDIRECTORY;
  if (csidl < 0) return false;

  out = win::folder_path(csidl);
  return !out.empty();
}

inline void create_directories(const std::string& path) {
  if (path.empty()) return;
  // SHCreateDirectoryExA needs an absolute path, build the chain manually instead
  std::string current;
  for (size_t i = 0; i < path.size(); i++) {
    char c = path[i];
    if ((c == '\\' || c == '/') && !current.empty() && current[current.size() - 1] != ':')
      CreateDirectoryA(current.c_str(), NULL);
    current += c;
  }
  CreateDirectoryA(current.c_str(), NULL);
}

inline void delete_file(const std::string& path) { DeleteFileA(path.c_str()); }

inline void move_file(const std::string& from, const std::string& to) {
  MoveFileExA(from.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH | MOVEFILE_REPLACE_EXISTING);
}

inline bool list_directory(const std::string& directory, std::vector<std::string>& names) {
  names.clear();
  std::string mask = directory.empty() ? std::string("*") : directory + "\\*";

  WIN32_FIND_DATAA find_data;
  HANDLE find_handle = FindFirstFileA(mask.c_str(), &find_data);
  if (find_handle == INVALID_HANDLE_VALUE) return false;

  do {
    if (find_data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
    names.push_back(find_data.cFileName);
  } while (FindNextFileA(find_handle, &find_data));

  FindClose(find_handle);
  return true;
}

inline bool query_modules(std::list<module_entry_t>& modules) {
  const DWORD kMaxLoadedModules = 1024;
  modules.clear();

  std::vector<HMODULE> handles(kMaxLoadedModules);
  DWORD bytes_needed = 0;
  HANDLE process = GetCurrentProcess();

  if (!EnumProcessModules(process, &handles[0], kMaxLoadedModules * sizeof(HMODULE), &bytes_needed)) return false;

  size_t count = bytes_needed / sizeof(HMODULE);
  if (count > kMaxLoadedModules) count = kMaxLoadedModules;

  for (size_t i = 0; i < count; i++) {
    MODULEINFO info;
    if (!GetModuleInformation(process, handles[i], &info, sizeof(info))) continue;

    module_entry_t e;
    e.base_address = reinterpret_cast<intptr_t>(info.lpBaseOfDll);
    e.size = info.SizeOfImage;

    char name[MAX_PATH + 1];
    if (GetModuleFileNameExA(process, handles[i], name, MAX_PATH)) e.image_name = name;
    if (GetModuleBaseNameA(process, handles[i], name, MAX_PATH)) e.module_name = name;

    win::query_version_info(handles[i], e);
    modules.push_back(e);
  }
  return true;
}

inline bool query_module(const void* address, module_entry_t& module) {
  HMODULE handle = win::module_by_address(address);
  if (!handle) return false;

  module = module_entry_t();
  module.base_address = reinterpret_cast<intptr_t>(handle);
  MODULEINFO info;
  if (GetModuleInformation(GetCurrentProcess(), handle, &info, sizeof(info))) module.size = info.SizeOfImage;

  module.image_name = win::module_file_name(handle);
  size_t name_pos = module.image_name.find_last_of("\\/");
  module.module_name = name_pos == std::string::npos ? module.image_name : module.image_name.substr(name_pos + 1);

  win::query_version_info(handle, module);
  return true;
}

inline bool query_page(intptr_t address, int& access) {
  MEMORY_BASIC_INFORMATION info;
  if (!VirtualQuery(reinterpret_cast<LPCVOID>(address), &info, sizeof(info))) return false;
  if (info.State != MEM_COMMIT) return false;

  access = 0;
  DWORD protect = info.Protect & 0xFF;
  if (protect == PAGE_READONLY || protect == PAGE_READWRITE || protect == PAGE_EXECUTE_READ ||
      protect == PAGE_EXECUTE_READWRITE || protect == PAGE_WRITECOPY || protect == PAGE_EXECUTE_WRITECOPY)
    access |= kPageRead;
  if (protect == PAGE_READWRITE || protect == PAGE_EXECUTE_READWRITE || protect == PAGE_WRITECOPY ||
      protect == PAGE_EXECUTE_WRITECOPY)
    access |= kPageWrite;
  if (protect == PAGE_EXECUTE || protect == PAGE_EXECUTE_READ || protect == PAGE_EXECUTE_READWRITE ||
      protect == PAGE_EXECUTE_WRITECOPY)
    access |= kPageExec;
  if (info.Protect & PAGE_GUARD) access = 0;
  return true;
}

inline void* allocate_page_at(intptr_t address, size_t size) {
  MEMORY_BASIC_INFORMATION info;
  if (!VirtualQuery(reinterpret_cast<LPCVOID>(address), &info, sizeof(info))) return NULL;
  if (info.State != MEM_FREE) return NULL;

  void* page = VirtualAlloc(reinterpret_cast<LPVOID>(address), size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
  if (page && page != reinterpret_cast<void*>(address)) {
    VirtualFree(page, 0, MEM_RELEASE);
    return NULL;
  }
  return page;
}

inline bool free_page(void* address, size_t size) {
  (void)size;
  return VirtualFree(address, 0, MEM_RELEASE) ? true : false;
}

inline bool module_teardown_is_process_exit(const void* module_address) {
  // The executable is only torn down by exit()
  if (win::module_by_address(module_address) == GetModuleHandleA(NULL)) return true;

  typedef BOOLEAN(WINAPI * dll_shutdown_in_progress_fn)();
  HMODULE ntdll = GetModuleHandleA("ntdll.dll");
  dll_shutdown_in_progress_fn in_progress =
      ntdll ? reinterpret_cast<dll_shutdown_in_progress_fn>(
                  reinterpret_cast<void*>(GetProcAddress(ntdll, "RtlDllShutdownInProgress")))
            : NULL;

  // Unknown means FreeLibrary: handing the logger over is safe in both cases,
  // keeping it alive in an unloaded binary is not.
  return in_progress ? in_progress() != FALSE : false;
}

inline bool threads_may_be_dead_at_exit() { return true; }

inline void console_write(int verb_level, const std::string& line) {
  HANDLE console = GetStdHandle(STD_OUTPUT_HANDLE);
  CONSOLE_SCREEN_BUFFER_INFO info;
  bool colored = console != INVALID_HANDLE_VALUE && console != NULL && GetConsoleScreenBufferInfo(console, &info);

  if (colored) {
    WORD color = info.wAttributes;
    switch (verb_level) {
      case 1: color = FOREGROUND_RED | FOREGROUND_INTENSITY; break;                     // fatal
      case 2: color = FOREGROUND_RED; break;                                            // error
      case 4: color = FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY; break;  // warning
      case 8: color = FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY; break;  // info
      case 16: color = FOREGROUND_GREEN; break;                                                          // debug
      default: break;
    }
    SetConsoleTextAttribute(console, color);
    fputs(line.c_str(), stdout);
    fflush(stdout);
    SetConsoleTextAttribute(console, info.wAttributes);
  } else {
    fputs(line.c_str(), stdout);
  }
}

inline bool environment_variable(const char* name, std::string& value) {
  if (!name) return false;
  DWORD size = GetEnvironmentVariableA(name, NULL, 0);
  if (!size) return false;
  std::vector<char> buffer(size);
  DWORD len = GetEnvironmentVariableA(name, &buffer[0], size);
  if (len >= size) return false;
  value.assign(&buffer[0], len);
  return true;
}

inline void debug_output(const char* text) {
  if (!text) return;
  OutputDebugStringA(text);
  fputs(text, stderr);
}

}  // namespace platform
}  // namespace LOG_ABI_NAMESPACE
}  // namespace detail
}  // namespace logging

#include <log/platform/windows/registry_windows.h>

#endif /*LOGGER_PLATFORM_WINDOWS_HEADER*/
