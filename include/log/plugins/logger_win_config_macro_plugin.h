#ifndef LOGGER_WIN_CONFIG_MACRO_PLUGIN
#define LOGGER_WIN_CONFIG_MACRO_PLUGIN

#include <log/logger_config.h>
#include <log/logger_pdetect.h>
#include <log/logger_pdefs.h>
#include <log/logger_interfaces.h>
#include <log/detail/logger_strutils.h>
#include <log/detail/logger_utils.h>
#include <log/platform/platform.h>

#define LOGGER_HAVE_BUILTIN_WIN_CONFIG_MACRO_PLUGIN  1

namespace logging {

class logger_win_config_macro_plugin : public logger_config_macro_plugin_interface {
public:
  logger_win_config_macro_plugin(const char* plugin_name = NULL) 
    : plugin_name_(plugin_name ? plugin_name : std::string()) {}

  virtual ~logger_win_config_macro_plugin() LOG_METHOD_OVERRIDE {}

  const char* type() const LOG_METHOD_OVERRIDE {
    return "win_config_macro";
  }

  const char* name() const LOG_METHOD_OVERRIDE { return plugin_name_.c_str(); }

  bool process(std::string& str) LOG_METHOD_OVERRIDE {
    int replaced;
    str = process_config_macro(str, replaced);
    return replaced > 0;
  }

protected:
  /**
  * \brief    Process configuration macroses
  * \param    str     configuration string with macroses
  * \return   String with replaced macroses
  */
  static std::string process_config_macro(std::string str, int& replaced) {
    using namespace detail;

    replaced = 0;
    if (str.find("$(") == std::string::npos) return str;

    // MODULE* resolve to the binary that runs this plugin, the one that owns the logger
    struct path_macro {
      const char* name;
      std::string (*value)();
    };
    static const path_macro kPathMacros[] = {
        {"CURRENTDIR", &platform::current_directory},
        {"TEMPPATH", &platform::temp_directory},
        {"EXEDIR", &utils::get_process_file_path},
        {"MODULEDIR", &utils::get_module_file_path},
        {"EXEFILENAME", &utils::get_process_file_name},
        {"MODULEFILENAME", &utils::get_module_file_name},
        {"MODULEFULLFILENAME", &utils::get_module_full_file_name},
        {"EXEFULLFILENAME", &utils::get_process_full_file_name},
    };

    for (size_t i = 0; i < sizeof(kPathMacros) / sizeof(kPathMacros[0]); i++) {
      std::string macro = std::string("$(") + kPathMacros[i].name + ")";
      if (str.find(macro) == std::string::npos) continue;
      str = str::replace(str, macro.c_str(), kPathMacros[i].value());
      ++replaced;
    }

    // left untouched where the platform has no such directory
    static const char* const kSpecialDirs[] = {"SYSTEMPATH", "WINDOWSPATH", "COMMONAPPDATA", "USERAPPDATA",
                                               "DESKTOPDIR"};
    for (size_t i = 0; i < sizeof(kSpecialDirs) / sizeof(kSpecialDirs[0]); i++) {
      std::string macro = std::string("$(") + kSpecialDirs[i] + ")";
      std::string dir;
      if (str.find(macro) == std::string::npos || !platform::special_directory(kSpecialDirs[i], dir)) continue;
      str = str::replace(str, macro.c_str(), dir);
      ++replaced;
    }

    return str;
  }

private:
  std::string plugin_name_;
};

class logger_win_config_macro_plugin_factory : public logger_plugin_default_factory<logger_win_config_macro_plugin> {
public:
  logger_win_config_macro_plugin_factory()
    : logger_plugin_default_factory<logger_win_config_macro_plugin>("win_config_macro", kLogPluginTypeConfigMacro) {}
  virtual ~logger_win_config_macro_plugin_factory() LOG_METHOD_OVERRIDE {}
};

}//namespace logging

#endif /*LOGGER_WIN_CONFIG_MACRO_PLUGIN*/
