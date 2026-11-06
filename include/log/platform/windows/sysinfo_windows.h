#ifndef LOGGER_PLATFORM_SYSINFO_WINDOWS_HEADER
#define LOGGER_PLATFORM_SYSINFO_WINDOWS_HEADER

#include <log/platform/sysinfo.h>

#include <windows.h>
#include <sddl.h>

#include <stdio.h>
#include <stdlib.h>

#ifdef LOG_COMPILER_MSVC
#pragma comment(lib, "advapi32.lib")
#endif /*LOG_COMPILER_MSVC*/

namespace logging {
namespace detail {
inline namespace LOG_ABI_NAMESPACE {
namespace platform {
namespace win {

inline std::string registry_string(HKEY root, const char* path, const char* value_name) {
  HKEY key = NULL;
  if (RegOpenKeyExA(root, path, 0, KEY_READ, &key) != ERROR_SUCCESS) return std::string();

  char buffer[512];
  DWORD size = sizeof(buffer) - 1;
  DWORD type = 0;
  LONG status = RegQueryValueExA(key, value_name, NULL, &type, reinterpret_cast<BYTE*>(buffer), &size);
  RegCloseKey(key);

  if (status != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ)) return std::string();
  buffer[size < sizeof(buffer) ? size : sizeof(buffer) - 1] = 0;
  return buffer;
}

/** GetVersionEx reports 6.2 to unmanifested processes on Windows 8.1+, ntdll tells the truth. */
inline bool real_os_version(OSVERSIONINFOEXW& info) {
  typedef LONG(WINAPI * rtl_get_version_fn)(OSVERSIONINFOEXW*);
  HMODULE ntdll = GetModuleHandleA("ntdll.dll");
  rtl_get_version_fn get_version =
      ntdll ? reinterpret_cast<rtl_get_version_fn>(reinterpret_cast<void*>(GetProcAddress(ntdll, "RtlGetVersion")))
            : NULL;
  if (!get_version) return false;

  memset(&info, 0, sizeof(info));
  info.dwOSVersionInfoSize = sizeof(info);
  return get_version(&info) == 0;
}

inline const char* processor_architecture_name(WORD arch) {
  switch (arch) {
    case PROCESSOR_ARCHITECTURE_INTEL: return "IA-32";
    case PROCESSOR_ARCHITECTURE_AMD64: return "AMD64";
    case PROCESSOR_ARCHITECTURE_IA64: return "IA64";
#ifdef PROCESSOR_ARCHITECTURE_ARM
    case PROCESSOR_ARCHITECTURE_ARM: return "ARM";
#endif
#ifdef PROCESSOR_ARCHITECTURE_ARM64
    case PROCESSOR_ARCHITECTURE_ARM64: return "ARM64";
#endif
    default: return "Unknown";
  }
}

}  // namespace win

inline std::string os_description() {
  std::string result;
  char line[512];

  SYSTEM_INFO si;
  memset(&si, 0, sizeof(si));
  GetNativeSystemInfo(&si);

  OSVERSIONINFOEXW version;
  if (win::real_os_version(version)) {
    snprintf(line, sizeof(line), "OS: Microsoft Windows %lu.%lu (build %lu)%s\n",
             static_cast<unsigned long>(version.dwMajorVersion), static_cast<unsigned long>(version.dwMinorVersion),
             static_cast<unsigned long>(version.dwBuildNumber),
             version.wProductType == VER_NT_WORKSTATION ? "" : ", server");
    result += line;
  }

  const char* kCurrentVersionKey = "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
  std::string product = win::registry_string(HKEY_LOCAL_MACHINE, kCurrentVersionKey, "ProductName");
  if (!product.empty()) {
    std::string display_version = win::registry_string(HKEY_LOCAL_MACHINE, kCurrentVersionKey, "DisplayVersion");
    std::string edition = win::registry_string(HKEY_LOCAL_MACHINE, kCurrentVersionKey, "EditionID");
    std::string build = win::registry_string(HKEY_LOCAL_MACHINE, kCurrentVersionKey, "CurrentBuildNumber");
    result += "OS from registry: " + product + " (" + edition + ")";
    if (!display_version.empty()) result += " / Version " + display_version;
    if (!build.empty()) result += " / Build " + build;
    result += "\n";
  }

  snprintf(line, sizeof(line), "Processor architecture: %s, count: %lu\n",
           win::processor_architecture_name(si.wProcessorArchitecture),
           static_cast<unsigned long>(si.dwNumberOfProcessors));
  result += line;

  BOOL wow64 = FALSE;
  if (IsWow64Process(GetCurrentProcess(), &wow64) && wow64) result += "Used WOW64\n";

  snprintf(line, sizeof(line), "Uptime, seconds: %llu\n", static_cast<unsigned long long>(GetTickCount64() / 1000));
  result += line;
  return result;
}

inline std::string host_name() {
  char buffer[MAX_PATH];
  DWORD size = sizeof(buffer);
  if (GetComputerNameExA(ComputerNamePhysicalDnsFullyQualified, buffer, &size)) return buffer;
  size = sizeof(buffer);
  if (GetComputerNameA(buffer, &size)) return buffer;
  return std::string();
}

inline std::string user_name() {
  char buffer[MAX_PATH];
  DWORD size = sizeof(buffer);
  if (!GetUserNameA(buffer, &size)) return std::string();
  return buffer;
}

inline std::string user_id() {
  HANDLE token = NULL;
  if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return std::string();

  std::string result;
  DWORD len = 0;
  GetTokenInformation(token, TokenUser, NULL, 0, &len);
  if (len) {
    std::vector<char> buffer(len);
    TOKEN_USER* user = reinterpret_cast<TOKEN_USER*>(&buffer[0]);
    char* sid = NULL;
    if (GetTokenInformation(token, TokenUser, user, len, &len) && ConvertSidToStringSidA(user->User.Sid, &sid)) {
      result = sid;
      LocalFree(sid);
    }
  }
  CloseHandle(token);
  return result;
}

inline std::string memory_status() {
  MEMORYSTATUSEX status;
  memset(&status, 0, sizeof(status));
  status.dwLength = sizeof(status);
  if (!GlobalMemoryStatusEx(&status)) return std::string();

  char text[512];
  snprintf(text, sizeof(text),
           "Total physical %llu, Total virtual %llu\n"
           "Available physical %llu, available virtual %llu, Load %d%%\n"
           "Page file size: %llu, page memory available %llu",
           static_cast<unsigned long long>(status.ullTotalPhys), static_cast<unsigned long long>(status.ullTotalVirtual),
           static_cast<unsigned long long>(status.ullAvailPhys), static_cast<unsigned long long>(status.ullAvailVirtual),
           static_cast<int>(status.dwMemoryLoad), static_cast<unsigned long long>(status.ullTotalPageFile),
           static_cast<unsigned long long>(status.ullAvailPageFile));
  return text;
}

}  // namespace platform
}  // namespace LOG_ABI_NAMESPACE
}  // namespace detail
}  // namespace logging

#endif /*LOGGER_PLATFORM_SYSINFO_WINDOWS_HEADER*/
