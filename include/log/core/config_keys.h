// Known configuration keys: canonical names, short aliases, defaults and descriptions.
//
// The same names work from code (LOG_SET_CONFIG_PARAM), INI files, the registry
// and the CROSSLOGGER_CONFIG environment variable. A key is "type:instance:name",
// "type::name" or a plain "name"; a plain name belongs to the "logger" section,
// which plugins also fall back to (cfg::get_logcfg_string).
//
// Aliases and readable values ("level = debug", "max_size = 10M") are turned into
// the canonical form when a value enters the configuration, so plugins, also
// those of older logger versions, only ever see canonical names and numbers.
#ifndef LOGGER_CORE_CONFIG_KEYS_HEADER
#define LOGGER_CORE_CONFIG_KEYS_HEADER

#include <log/logger_cfg.h>
#include <log/logger_config.h>

#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>

#include <string>
#include <vector>

namespace logging {
namespace detail {

static const char* const kDefaultHeaderFormat =
    "[$(V)] $(dd).$(MM).$(yyyy) $(hh):$(mm):$(ss).$(ttt) [$(PID):$(TID)] "
    "[$(module)!$(function)]";

struct config_key_info {
  const char* section;        // plugin type or "logger"
  const char* name;           // canonical name, the one plugins read
  const char* aliases;        // space separated
  const char* default_value;  // NULL if it depends on the context
  const char* description;
};

inline const config_key_info* config_keys(size_t& count) {
  static const config_key_info kKeys[] = {
      {"logger", "Verbose", "level", "31",
       "Records to write: a mask of logger_verbose_level values or names separated by spaces: fatal, error, "
       "warning, info, debug (each includes the more severe ones), all, normal, optimal, mute"},
      {"logger", "HdrFormat", "HeaderFormat header", kDefaultHeaderFormat, "Record header template"},
      {"logger", "LoadPlugins", "plugins", "",
       "Plugins to load: type or type:instance separated by spaces. Short names: console, file, ini, registry, "
       "macros, crash_handler, stacktrace, objmon, modules, binary, exception"},
      {"logger", "LoadPluginsFromConfig", "", "1", "Use plugin lists from INI, registry and environment, not only from code"},
      {"logger", "LogSysInfo", "sys_info", "1", "Write system information when the log session starts"},
      {"logger", "ProcessMacroInLogText", "", "0", "Expand $(...) config macros inside message texts"},
      {"logger", "RegistryConfigPath", "registry_path", LOG_REGISTRY_DEFAULT_KEY,
       "Registry key read by the registry config plugin (Windows)"},
      {"ini_config", "IniFilePaths", "paths", ".", "INI files to try, separated by ';'; the first one that parses is used"},
      {"file_output", "LogPath", "path", ".", "Directory of the log file"},
      {"file_output", "LogFileName", "name", "$(EXEFILENAME).log", "Log file name"},
      {"file_output", "ScrollFileSize", "max_size", "0",
       "Rotate the file when it grows over this size: bytes or a number with K, M or G; 0 never rotates"},
      {"file_output", "ScrollFileCount", "max_files", "0", "Rotated files to keep"},
      {"file_output", "ScrollFileEveryRun", "rotate_on_start", "0", "Rotate the file at every start"},
      {"file_output", "CreateLogDirectory", "create_dir", "1", "Create the log directory if it is missing"},
      {"file_output", "FlushFileEveryWrite", "flush", "0", "Flush the file after every record"},
      {"file_output", "Verbose", "level", NULL, "Records written to this file, logger::Verbose when not set"},
      {"runtime_debugging", "SymPath", "symbol_path", ".", "Symbol search path for stack traces (Windows)"},
      {"crash_dump", "CreateDumpFile", "", "1", "Write a minidump on crash where supported (Windows)"},
      {"crash_dump", "DumpPath", "", ".", "Directory of crash dumps"},
      {"crash_dump", "DumpName", "", "crashdump", "Crash dump file name prefix"},
      {"crash_dump", "CreateDumpDirectory", "", "0", "Create DumpPath if it is missing"},
      {"crash_dump", "ExitAppOnCrash", "", "0", "Terminate right after the crash report"},
      {"crash_dump", "ShowMessageOnCrash", "", "0", "Show the crash reason to the user when terminating"},
      {"objmon", "UseStacktrace", "stacktrace", "0", "Remember the creation stack of monitored objects"},
  };
  count = sizeof(kKeys) / sizeof(kKeys[0]);
  return kKeys;
}

/** Plugin type for a short name from LoadPlugins ("console" -> "console_output"), the name itself otherwise. */
inline std::string plugin_type_by_short_name(const std::string& name) {
  static const char* const kShortNames[][2] = {
      {"console", "console_output"},  {"file", "file_output"},           {"ini", "ini_config"},
      {"registry", "win_registry_config"}, {"macros", "win_config_macro"}, {"crash_handler", "crashhandler_cmd"},
      {"stacktrace", "stacktrace_cmd"}, {"objmon", "objmon_cmd"},       {"modules", "modules_cmd"},
      {"binary", "binary_cmd"},       {"exception", "exception_cmd"},
  };
  for (size_t i = 0; i < sizeof(kShortNames) / sizeof(kShortNames[0]); i++)
    if (name == kShortNames[i][0]) return kShortNames[i][1];
  return name;
}

namespace config_value {

inline std::string lower(std::string s) {
  for (size_t i = 0; i < s.size(); i++) s[i] = static_cast<char>(tolower(static_cast<unsigned char>(s[i])));
  return s;
}

inline bool is_number(const std::string& s) {
  size_t i = (!s.empty() && (s[0] == '-' || s[0] == '+')) ? 1 : 0;
  if (i >= s.size()) return false;
  for (; i < s.size(); i++)
    if (!isdigit(static_cast<unsigned char>(s[i]))) return false;
  return true;
}

inline std::string trim(const std::string& s) {
  size_t begin = s.find_first_not_of(" \t\r\n");
  if (begin == std::string::npos) return std::string();
  size_t end = s.find_last_not_of(" \t\r\n");
  return s.substr(begin, end - begin + 1);
}

/** "debug", "warning error", "all", ... to a verbose mask; false if a word is unknown. */
inline bool parse_verbose(const std::string& text, int& mask) {
  // logger_verbose_level values; the enum is not declared when logging is disabled
  const int kFatal = 1, kError = 2, kWarning = 4, kInfo = 8, kDebug = 16;
  const int kNormal = kFatal | kError | kWarning | kInfo;
  static const struct {
    const char* name;
    int mask;
  } kNames[] = {
      {"fatal", kFatal},
      {"error", kFatal | kError},
      {"warning", kFatal | kError | kWarning},
      {"warn", kFatal | kError | kWarning},
      {"info", kNormal},
      {"debug", kNormal | kDebug},
      {"all", kNormal | kDebug},
      {"normal", kNormal},
      {"optimal", LOG_OPTIMAL_INCLUDES_DEBUG ? kNormal | kDebug : kNormal},
      {"fatal_error", kFatal | kError},
      {"mute", 0},
      {"off", 0},
      {"none", 0},
  };
  std::string words = lower(text);
  for (size_t i = 0; i < words.size(); i++)
    if (words[i] == '|' || words[i] == ',' || words[i] == '+') words[i] = ' ';

  mask = 0;
  bool any = false;
  size_t pos = 0;
  while (pos < words.size()) {
    size_t begin = words.find_first_not_of(' ', pos);
    if (begin == std::string::npos) break;
    size_t end = words.find(' ', begin);
    std::string word = words.substr(begin, end == std::string::npos ? std::string::npos : end - begin);
    pos = end == std::string::npos ? words.size() : end;

    bool known = false;
    for (size_t i = 0; i < sizeof(kNames) / sizeof(kNames[0]); i++) {
      if (word == kNames[i].name) {
        mask |= kNames[i].mask;
        known = true;
        break;
      }
    }
    if (!known) return false;
    any = true;
  }
  return any;
}

/** "10M", "512k", "1G", "4096" to bytes; false if not a size. */
inline bool parse_size(const std::string& text, long long& bytes) {
  std::string s = lower(trim(text));
  size_t digits = 0;
  while (digits < s.size() && isdigit(static_cast<unsigned char>(s[digits]))) digits++;
  if (!digits) return false;

  long long value = atoll(s.substr(0, digits).c_str());
  std::string unit = trim(s.substr(digits));
  if (unit == "" || unit == "b") {
  } else if (unit == "k" || unit == "kb") {
    value *= 1024LL;
  } else if (unit == "m" || unit == "mb") {
    value *= 1024LL * 1024;
  } else if (unit == "g" || unit == "gb") {
    value *= 1024LL * 1024 * 1024;
  } else {
    return false;
  }
  bytes = value;
  return true;
}

}  // namespace config_value

/** Parts of a configuration key: "type:instance:name" -> section "type", leaf "name". */
struct config_key_parts {
  std::string prefix;   // everything before the leaf, with the separators
  std::string section;  // "logger" for plain names
  std::string leaf;

  explicit config_key_parts(const std::string& key) {
    size_t last = key.rfind(':');
    if (last == std::string::npos) {
      leaf = key;
      section = "logger";
      return;
    }
    prefix = key.substr(0, last + 1);
    leaf = key.substr(last + 1);
    section = key.substr(0, key.find(':'));
    if (section.empty()) section = "logger";
  }
};

/** Table entry for a canonical name or alias in the section, NULL if unknown. */
inline const config_key_info* find_config_key(const std::string& section, const std::string& name) {
  size_t count = 0;
  const config_key_info* keys = config_keys(count);
  for (size_t i = 0; i < count; i++) {
    if (section != keys[i].section) continue;
    if (name == keys[i].name) return &keys[i];

    std::string aliases = std::string(" ") + keys[i].aliases + " ";
    if (aliases.find(" " + name + " ") != std::string::npos) return &keys[i];
  }
  // every output reads Verbose, also outputs of other plugins
  if (name == "level" || name == "Verbose") return &keys[0];
  return NULL;
}

/**
 * \brief  Whether the key would be read by the logger or its builtin plugins.
 *         Sections of other plugins are not known here and always pass.
 */
inline bool is_known_config_key(const std::string& key) {
  if (key.compare(0, 5, "load:") == 0) return true;
  config_key_parts parts(key);

  size_t count = 0;
  const config_key_info* keys = config_keys(count);
  bool section_known = false;
  for (size_t i = 0; i < count; i++) {
    if (parts.section != keys[i].section) continue;
    section_known = true;
    if (find_config_key(keys[i].section, parts.leaf)) return true;
  }
  if (!section_known) return true;

  // the logger section is the fallback for every plugin, so any plugin key is valid there
  if (parts.section == "logger") {
    for (size_t i = 0; i < count; i++)
      if (find_config_key(keys[i].section, parts.leaf)) return true;
  }
  return false;
}

/**
 * \brief  Canonical form of a configuration entry: alias names replaced, readable
 *         values of numeric keys converted ("debug" -> "31", "10M" -> "10485760").
 * \return true if the key or the value changed
 */
inline bool canonical_config_entry(const std::string& key, const std::string& value, std::string& canonical_key,
                                   std::string& canonical_value) {
  canonical_key = key;
  canonical_value = value;

  config_key_parts parts(key);
  const config_key_info* info = find_config_key(parts.section, parts.leaf);
  if (!info) return false;

  canonical_key = parts.prefix + info->name;

  std::string name(info->name);
  std::string trimmed = config_value::trim(value);
  if (name == "Verbose" && !config_value::is_number(trimmed)) {
    int mask = 0;
    if (config_value::parse_verbose(trimmed, mask)) {
      char buf[16];
      snprintf(buf, sizeof(buf), "%d", mask);
      canonical_value = buf;
    }
  } else if (name == "ScrollFileSize" && !config_value::is_number(trimmed)) {
    long long bytes = 0;
    if (config_value::parse_size(trimmed, bytes)) {
      char buf[24];
      snprintf(buf, sizeof(buf), "%lld", bytes > INT_MAX ? static_cast<long long>(INT_MAX) : bytes);
      canonical_value = buf;
    }
  }
  return canonical_key != key || canonical_value != value;
}

/** Puts canonical entries next to alias ones, see canonical_config_entry. */
inline void canonicalize_config(logging::cfg::KeyValueTypeList& config) {
  std::vector<logging::cfg::KeyValueType> canonical;
  for (logging::cfg::KeyValueTypeList::iterator it = config.begin(); it != config.end(); ++it) {
    std::string key, value;
    if (!canonical_config_entry(it->first, it->second, key, value)) continue;
    if (key == it->first)
      it->second = value;
    else
      canonical.push_back(logging::cfg::KeyValueType(key, value));
  }
  for (size_t i = 0; i < canonical.size(); i++) {
    bool found = false;
    for (logging::cfg::KeyValueTypeList::iterator it = config.begin(); it != config.end(); ++it) {
      if (it->first == canonical[i].first) {
        it->second = canonical[i].second;
        found = true;
        break;
      }
    }
    if (!found) config.push_back(canonical[i]);
  }
}

/**
 * \brief  "key=value;key=value" (also newline separated) as used by the
 *         CROSSLOGGER_CONFIG environment variable.
 */
inline void parse_config_assignments(const std::string& text, logging::cfg::KeyValueTypeList& out) {
  size_t pos = 0;
  while (pos <= text.size()) {
    size_t end = text.find_first_of(";\n", pos);
    if (end == std::string::npos) end = text.size();
    std::string item = config_value::trim(text.substr(pos, end - pos));
    size_t eq = item.find('=');
    if (eq != std::string::npos) {
      std::string key = config_value::trim(item.substr(0, eq));
      if (!key.empty()) out.push_back(logging::cfg::KeyValueType(key, config_value::trim(item.substr(eq + 1))));
    }
    pos = end + 1;
  }
}

}  // namespace detail
}  // namespace logging

#endif /*LOGGER_CORE_CONFIG_KEYS_HEADER*/
