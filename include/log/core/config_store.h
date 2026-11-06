// Logger configuration.
//
// Two key/value lists are kept:
//   user       values set from code (set_config_param); they always win
//   effective  what plugins and the logger read: config plugin values
//              (ini, registry, ...), then the environment, overridden by
//              the user values
// Keys are "type:name:key", "type::key" or plain "key"; see
// cfg::get_logcfg_string for the lookup order and config_keys.h for the
// known keys and their aliases.
#ifndef LOGGER_CORE_CONFIG_STORE_HEADER
#define LOGGER_CORE_CONFIG_STORE_HEADER

#include <log/core/config_keys.h>
#include <log/detail/logger_cfgfn.h>
#include <log/detail/logger_strutils.h>
#include <log/logger_verbose.h>

#include <stdlib.h>

#include <map>
#include <mutex>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace logging {
namespace detail {

/** Values of the "logger" section the core itself uses. */
struct logger_settings {
  int verbose;                     // Verbose: mask of logger_verbose_level
  std::string header_format;       // HdrFormat
  bool log_sys_info;               // LogSysInfo: system information at session start
  bool process_macro_in_log_text;  // ProcessMacroInLogText: expand $(...) in messages
  bool load_plugins_from_config;   // LoadPluginsFromConfig: honor load lists from ini/registry, not only from code

  logger_settings()
      : verbose(logger_verbose_all),
        header_format(kDefaultHeaderFormat),
        log_sys_info(true),
        process_macro_in_log_text(false),
        load_plugins_from_config(true) {}

  static logger_settings decode(const cfg::KeyValueTypeList& config) {
    const std::string kSection = "logger";
    const std::string kNoName;
    logger_settings s;
    s.verbose = cfg::get_logcfg_int(config, kSection, kNoName, "Verbose", logger_verbose_all);
    s.header_format = cfg::get_logcfg_string(config, kSection, kNoName, "HdrFormat", kDefaultHeaderFormat);
    s.log_sys_info = cfg::get_logcfg_int(config, kSection, kNoName, "LogSysInfo", 1) != 0;
    s.process_macro_in_log_text = cfg::get_logcfg_int(config, kSection, kNoName, "ProcessMacroInLogText", 0) != 0;
    s.load_plugins_from_config = cfg::get_logcfg_int(config, kSection, kNoName, "LoadPluginsFromConfig", 1) != 0;
    return s;
  }
};

/** Plugin instance requested by configuration: factory type and instance name. */
typedef std::pair<std::string, std::string> plugin_request;

/**
 * Plugins a configuration asks for:
 *   logger::LoadPlugins = type1 type2:name2 ...
 *   load:type = 1, load:type:name = 1   (a value of 0 disables the entry)
 */
inline std::vector<plugin_request> requested_plugins(const cfg::KeyValueTypeList& config) {
  std::vector<plugin_request> result;

  std::vector<std::string> listed;
  str::split(cfg::get_logcfg_string(config, "logger", std::string(), "LoadPlugins"), listed);
  for (size_t i = 0; i < listed.size(); i++) {
    if (listed[i].empty()) continue;
    std::vector<std::string> parts;
    str::split(listed[i], parts, ':');
    result.push_back(plugin_request(plugin_type_by_short_name(parts[0]), parts.size() > 1 ? parts[1] : std::string()));
  }

  const std::string kLoadPrefix = "load:";
  for (cfg::KeyValueTypeList::const_iterator it = config.begin(); it != config.end(); ++it) {
    if (!str::starts_with(it->first, kLoadPrefix) || atoi(it->second.c_str()) == 0) continue;
    std::vector<std::string> parts;
    str::split(it->first.substr(kLoadPrefix.size()), parts, ':');
    if (parts.size() == 1)
      result.push_back(plugin_request(plugin_type_by_short_name(parts[0]), std::string()));
    else if (parts.size() == 2)
      result.push_back(plugin_request(plugin_type_by_short_name(parts[0]), parts[1]));
  }
  return result;
}

class config_store {
 public:
  void set_user(const std::string& key, const std::string& value) {
    std::lock_guard<std::mutex> lock(mutex_);
    cfg::set_value(user_, key, value);
  }

  cfg::KeyValueTypeList user() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return user_;
  }

  void set_user_list(const cfg::KeyValueTypeList& user) {
    std::lock_guard<std::mutex> lock(mutex_);
    user_ = user;
  }

  cfg::KeyValueTypeList effective() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return effective_;
  }

  void set_effective(const cfg::KeyValueTypeList& config) {
    std::lock_guard<std::mutex> lock(mutex_);
    effective_ = config;
  }

  /** Exact key lookup in the effective configuration. */
  bool get(const std::string& key, std::string& value) const {
    std::lock_guard<std::mutex> lock(mutex_);
    bool found = false;
    value = cfg::get_value(effective_, key, std::string(), &found);
    return found;
  }

  /** Where the effective value of a key came from: "code", "env" or a config plugin type. */
  void set_source(const std::string& key, const std::string& source) {
    std::lock_guard<std::mutex> lock(mutex_);
    sources_[key] = source;
  }

  std::string source(const std::string& key) const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::map<std::string, std::string>::const_iterator it = sources_.find(key);
    return it == sources_.end() ? std::string() : it->second;
  }

  /** \return true the first time the key is reported */
  bool mark_reported(const std::string& key) {
    std::lock_guard<std::mutex> lock(mutex_);
    return reported_.insert(key).second;
  }

 private:
  cfg::KeyValueTypeList user_;
  cfg::KeyValueTypeList effective_;
  std::map<std::string, std::string> sources_;
  std::set<std::string> reported_;
  mutable std::mutex mutex_;
};

}  // namespace detail
}  // namespace logging

#endif /*LOGGER_CORE_CONFIG_STORE_HEADER*/
