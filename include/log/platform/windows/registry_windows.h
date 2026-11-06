// Windows registry reading for the registry config plugin.
#ifndef LOGGER_PLATFORM_REGISTRY_WINDOWS_HEADER
#define LOGGER_PLATFORM_REGISTRY_WINDOWS_HEADER

#include <log/platform/api.h>

#include <windows.h>
#include <stdio.h>

#include <string>
#include <utility>
#include <vector>

namespace logging {
namespace detail {
inline namespace LOG_ABI_NAMESPACE {
namespace platform {
namespace win {

struct registry_helper {
  static HKEY reg_base_key_by_string(const std::string& storage) {
    if (storage == "HKLM" || storage == "HKEY_LOCAL_MACHINE") return HKEY_LOCAL_MACHINE;
    if (storage == "HKCU" || storage == "HKEY_CURRENT_USER") return HKEY_CURRENT_USER;
    if (storage == "HKCR" || storage == "HKEY_CLASSES_ROOT") return HKEY_CLASSES_ROOT;
    if (storage == "HKU" || storage == "HKEY_USERS") return HKEY_USERS;
    return HKEY_CURRENT_USER;
  }

  static bool reg_query_subkeys_values(HKEY base_key, const std::string& reg_path, std::vector<std::string>& subkeys,
                                       std::vector<std::string>& values) {
    const DWORD kMaxKeyLength = 255;
    const DWORD kMaxValueNameLength = 16383;

    subkeys.clear();
    values.clear();

    HKEY hkey;
    if (RegOpenKeyExA(base_key, reg_path.c_str(), 0, KEY_READ, &hkey) != ERROR_SUCCESS) return false;

    DWORD subkeys_count = 0;
    DWORD values_count = 0;
    if (RegQueryInfoKeyA(hkey, NULL, NULL, NULL, &subkeys_count, NULL, NULL, &values_count, NULL, NULL, NULL,
                         NULL) != ERROR_SUCCESS) {
      RegCloseKey(hkey);
      return false;
    }

    char key_name[kMaxKeyLength + 1];
    for (DWORD i = 0; i < subkeys_count; i++) {
      DWORD name_length = kMaxKeyLength + 1;
      if (RegEnumKeyExA(hkey, i, key_name, &name_length, NULL, NULL, NULL, NULL) == ERROR_SUCCESS)
        subkeys.push_back(key_name);
    }

    std::vector<char> value_name(kMaxValueNameLength + 1);
    for (DWORD i = 0; i < values_count; i++) {
      DWORD name_length = kMaxValueNameLength + 1;
      value_name[0] = '\0';
      if (RegEnumValueA(hkey, i, &value_name[0], &name_length, NULL, NULL, NULL, NULL) == ERROR_SUCCESS)
        values.push_back(&value_name[0]);
    }

    RegCloseKey(hkey);
    return true;
  }

  static bool get_reg_dword_value(HKEY base_key, const std::string& reg_path, const std::string& value_name,
                                  unsigned long& value) {
    HKEY hkey;
    if (RegOpenKeyExA(base_key, reg_path.c_str(), 0, KEY_QUERY_VALUE, &hkey) != ERROR_SUCCESS) return false;

    DWORD type = REG_NONE;
    DWORD data = 0;
    DWORD size = sizeof(data);
    LONG ret = RegQueryValueExA(hkey, value_name.c_str(), NULL, &type, reinterpret_cast<BYTE*>(&data), &size);
    RegCloseKey(hkey);

    if (ret != ERROR_SUCCESS || type != REG_DWORD) return false;
    value = data;
    return true;
  }

  static bool get_reg_sz_value(HKEY base_key, const std::string& reg_path, const std::string& value_name,
                               std::string& result) {
    HKEY hkey;
    if (RegOpenKeyExA(base_key, reg_path.c_str(), 0, KEY_QUERY_VALUE, &hkey) != ERROR_SUCCESS) return false;

    DWORD type = REG_NONE;
    DWORD size = 0;
    LONG ret = RegQueryValueExA(hkey, value_name.c_str(), NULL, &type, NULL, &size);
    if (ret != ERROR_SUCCESS || type != REG_SZ) {
      RegCloseKey(hkey);
      return false;
    }

    std::vector<char> value;
    do {
      value.resize(size + 1);
      size = static_cast<DWORD>(value.size());
      ret = RegQueryValueExA(hkey, value_name.c_str(), NULL, &type, reinterpret_cast<BYTE*>(&value[0]), &size);
    } while (ret == ERROR_MORE_DATA);
    RegCloseKey(hkey);

    if (ret != ERROR_SUCCESS) return false;
    value.resize(size);
    value.push_back('\0');
    result = &value[0];
    return true;
  }

  static void read_tree(HKEY base_key, const std::string& reg_path, const std::string& prefix,
                        std::vector<std::pair<std::string, std::string> >& out) {
    std::vector<std::string> subkeys;
    std::vector<std::string> values;
    if (!reg_query_subkeys_values(base_key, reg_path, subkeys, values)) return;

    for (size_t i = 0; i < values.size(); i++) {
      std::string text;
      unsigned long number;
      if (get_reg_sz_value(base_key, reg_path, values[i], text)) {
        out.push_back(std::make_pair(prefix + values[i], text));
      } else if (get_reg_dword_value(base_key, reg_path, values[i], number)) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%lu", number);
        out.push_back(std::make_pair(prefix + values[i], std::string(buf)));
      }
    }

    for (size_t i = 0; i < subkeys.size(); i++)
      read_tree(base_key, reg_path + "\\" + subkeys[i], prefix + subkeys[i] + ":", out);
  }
};

}  // namespace win

inline bool read_registry_tree(const std::string& key_path,
                               std::vector<std::pair<std::string, std::string> >& values) {
  size_t root_end = key_path.find_first_of("\\/");
  if (root_end == std::string::npos) return false;

  HKEY root = win::registry_helper::reg_base_key_by_string(key_path.substr(0, root_end));
  std::string path = key_path.substr(root_end + 1);

  std::vector<std::string> subkeys;
  std::vector<std::string> names;
  if (!win::registry_helper::reg_query_subkeys_values(root, path, subkeys, names)) return false;

  win::registry_helper::read_tree(root, path, std::string(), values);
  return true;
}

}  // namespace platform
}  // namespace LOG_ABI_NAMESPACE
}  // namespace detail
}  // namespace logging

#endif /*LOGGER_PLATFORM_REGISTRY_WINDOWS_HEADER*/
