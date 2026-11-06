
#ifndef LOGGER_WIN_REGISTRY_CONFIG_PLUGIN_HEADER
#define LOGGER_WIN_REGISTRY_CONFIG_PLUGIN_HEADER

#include <log/logger_config.h>
#include <log/logger_pdetect.h>
#include <log/logger_pdefs.h>
#include <log/logger_interfaces.h>

#include <log/detail/logger_strutils.h>
#include <log/detail/logger_cfgfn.h>
#include <log/platform/platform.h>

#include <string>
#include <utility>
#include <vector>

#define LOGGER_HAVE_BUILTIN_WIN_REGISTRY_CONFIG_PLUGIN  1

namespace logging {

class logger_win_registry_config_plugin : public logger_config_plugin_interface {
public:
  logger_win_registry_config_plugin(const char* plugin_name = NULL)
    : plugin_name_(plugin_name == NULL ? std::string() : plugin_name) {
  }

  virtual ~logger_win_registry_config_plugin() {}

  const char* type() const { return "win_registry_config"; }
  const char* name() const { return plugin_name_.c_str(); }

  bool reload(cfg::KeyValueTypeList& config) {
    const std::string kLoggerConfigTypeName = "logger";
    const std::string kRegistryConfigPathParamName = "RegistryConfigPath";

    std::string key_path = detail::cfg::get_logcfg_string(config, kLoggerConfigTypeName, 
      std::string(), kRegistryConfigPathParamName, std::string());

    if (key_path == "") key_path = LOG_REGISTRY_DEFAULT_KEY;

    std::vector<std::pair<std::string, std::string> > values;
    if (!detail::platform::read_registry_tree(key_path, values)) return false;

    // values of the key itself are logger parameters, "sub:key:value" become ":sub:key:value"
    for (size_t i = 0; i < values.size(); i++) {
      const std::string& name = values[i].first;
      std::string config_key = name.find(':') == std::string::npos ? "logger::" + name : ":" + name;
      detail::cfg::set_value(config, config_key, values[i].second);
    }
    return true;
  }

private:
  std::string plugin_name_;
};

class logger_win_registry_config_plugin_factory : public logger_plugin_default_factory<logger_win_registry_config_plugin> {
public:
  logger_win_registry_config_plugin_factory()
    : logger_plugin_default_factory<logger_win_registry_config_plugin>("win_registry_config", kLogPluginTypeConfig) {}
  virtual ~logger_win_registry_config_plugin_factory() LOG_METHOD_OVERRIDE {}
};

}//namespace logging

#endif /*LOGGER_WIN_REGISTRY_CONFIG_PLUGIN_HEADER*/
