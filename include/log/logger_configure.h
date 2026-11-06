// Typed configuration on top of LOG_SET_CONFIG_PARAM.
//
//   logging::configure(logging::config::desktop()
//       .level("debug")
//       .file("$(EXEDIR)/logs")
//       .rotate(10 << 20, 10));
//
// configure() writes canonical keys (see core/config_keys.h) and LoadPlugins,
// so it works with any logger version, an older logger_dll included. It adds
// and changes settings; plugins loaded before stay loaded.
#ifndef LOGGER_CONFIGURE_HEADER
#define LOGGER_CONFIGURE_HEADER

#include <log/logger.h>
#include <log/core/config_keys.h>

#include <stdio.h>

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace logging {

class config {
 public:
  typedef std::vector<std::pair<std::string, std::string> > values_type;

  /** Console output. */
  static config defaults() { return config().console(true); }

  /** Console, a rotating file in $(EXEDIR)/logs, crash handler and stack traces. */
  static config desktop() {
    return config().console(true).file("$(EXEDIR)/logs").rotate(10 * 1024 * 1024, 10).crash_handler(true).stacktrace(true);
  }

  /** Console with debug records and no system information, for test executables. */
  static config tests() { return config().console(true).level("debug").sys_info(false); }

  /** Console without debug records and system information. */
  static config embedded() { return config().console(true).level("info").sys_info(false); }

  /** Mask of LOGGER_VERBOSE_* values. */
  config& level(int verbose_mask) { return set("logger::Verbose", number(verbose_mask)); }

  /** "debug", "info", "warning error", ...; the more severe levels are included. */
  config& level(const char* names) {
    int mask = 0;
    return detail::config_value::parse_verbose(names ? names : "", mask) ? level(mask) : *this;
  }

  config& header(const std::string& format) { return set("logger::HdrFormat", format); }
  config& sys_info(bool on) { return set("logger::LogSysInfo", on ? "1" : "0"); }

  config& console(bool on = true) { return plugin("console_output", on); }

  /** File output; an empty name keeps the default $(EXEFILENAME).log. */
  config& file(const std::string& directory, const std::string& name = std::string()) {
    plugin("file_output", true);
    set("file_output::LogPath", directory);
    if (!name.empty()) set("file_output::LogFileName", name);
    return *this;
  }

  /** Rotation of the file output: size in bytes (0 never), files to keep, rotate at every start. */
  config& rotate(long long max_size, int max_files, bool every_run = false) {
    set("file_output::ScrollFileSize", number(max_size));
    set("file_output::ScrollFileCount", number(max_files));
    return set("file_output::ScrollFileEveryRun", every_run ? "1" : "0");
  }

  config& flush_every_write(bool on) { return set("file_output::FlushFileEveryWrite", on ? "1" : "0"); }

  /** INI files to try, separated by ';'. */
  config& ini(const std::string& paths) {
    plugin("ini_config", true);
    return set("ini_config::IniFilePaths", paths);
  }

  /** Windows registry key, "HKCU\\Software\\App\\Logging"; empty uses LOG_REGISTRY_DEFAULT_KEY. */
  config& registry(const std::string& key_path = std::string()) {
    plugin("win_registry_config", true);
    return key_path.empty() ? *this : set("logger::RegistryConfigPath", key_path);
  }

  config& crash_handler(bool on = true) { return plugin("crashhandler_cmd", on); }
  config& stacktrace(bool on = true) { return plugin("stacktrace_cmd", on); }
  config& objmon(bool on = true) { return plugin("objmon_cmd", on); }
  config& modules(bool on = true) { return plugin("modules_cmd", on); }

  /** Any plugin: "type" or "type:instance". */
  config& plugin(const std::string& type, bool on = true) {
    std::vector<std::string>::iterator it = std::find(plugins_.begin(), plugins_.end(), type);
    if (on && it == plugins_.end()) plugins_.push_back(type);
    if (!on && it != plugins_.end()) plugins_.erase(it);
    return *this;
  }

  /** Any key, see core/config_keys.h. */
  config& set(const std::string& key, const std::string& value) {
    for (size_t i = 0; i < values_.size(); i++) {
      if (values_[i].first == key) {
        values_[i].second = value;
        return *this;
      }
    }
    values_.push_back(std::make_pair(key, value));
    return *this;
  }

  /** Keys in the order configure() sets them; LoadPlugins comes last, so plugins start with the final values. */
  values_type values() const {
    values_type result = values_;
    std::string plugins = "builtin win_config_macro";
    for (size_t i = 0; i < plugins_.size(); i++) plugins += " " + plugins_[i];
    result.push_back(std::make_pair(std::string("logger::LoadPlugins"), plugins));
    return result;
  }

 private:
  static std::string number(long long value) {
    char buf[24];
    snprintf(buf, sizeof(buf), "%lld", value);
    return buf;
  }

  std::vector<std::string> plugins_;
  values_type values_;
};

/** Applies the configuration to the default logger of this module. */
inline void configure(const config& settings) {
  config::values_type values = settings.values();
  for (size_t i = 0; i < values.size(); i++) {
    LOG_SET_CONFIG_PARAM(values[i].first.c_str(), values[i].second.c_str());
  }
  LOG_RELOAD_CONFIG();
  (void)values;
}

}  // namespace logging

#endif /*LOGGER_CONFIGURE_HEADER*/
