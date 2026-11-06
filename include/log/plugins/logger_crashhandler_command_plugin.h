// Crash reporting: on an unhandled exception or a fatal signal the logger writes the
// reason, loaded modules, the stack trace and live monitored objects, then (Windows)
// a minidump. Install with LOG_CMD(0x100A, 0, NULL, 0), remove with LOG_CMD(0x100B, 0, NULL, 0).
//
// Config (all optional):
//   crash_dump::CreateDumpFile       1 (default) write a dump where supported
//   crash_dump::DumpPath             directory, "." by default
//   crash_dump::DumpName             file name prefix, "crashdump" by default
//   crash_dump::CreateDumpDirectory  1 to create DumpPath
//   crash_dump::ExitAppOnCrash       1 to terminate right after the report
//   crash_dump::ShowMessageOnCrash   1 to show the reason to the user when terminating
//   runtime_debugging::SymPath       extra symbol directories (Windows)

#ifndef LOGGER_CRASHHANDLER_COMMAND_PLUGIN
#define LOGGER_CRASHHANDLER_COMMAND_PLUGIN

#include <log/logger_config.h>
#include <log/logger_pdetect.h>
#include <log/logger_pdefs.h>
#include <log/logger_sysinclib.h>
#include <log/logger_interfaces.h>
#include <log/logger_userdefs.h>
#include <log/logger_verbose.h>
#include <log/detail/logger_strutils.h>
#include <log/detail/logger_utils.h>
#include <log/platform/crash.h>

#include <stdlib.h>

namespace logging {

class logger_crashhandler_command_plugin : public logger_command_plugin_interface {
public:
  const int kCrashHandlerInstallCommandId = 0x100A;
  const int kCrashHandlerUninstallCommandId = 0x100B;

  // for internal use, user should not call it directly
  const int kCrashExecutePrivateCommandId = 0x100C;

  logger_crashhandler_command_plugin(const char* name = NULL) : plugin_name_(name ? name : ""), logger_(NULL) {}
  virtual ~logger_crashhandler_command_plugin() LOG_METHOD_OVERRIDE {}

  const char* type() const LOG_METHOD_OVERRIDE { return "crashhandler_cmd"; }

  const char* name() const LOG_METHOD_OVERRIDE { return plugin_name_.c_str(); }

  void get_cmd_ids(int* out_cmd_ids, int max_cmds) const LOG_METHOD_OVERRIDE {
    if (max_cmds < 3)
      return;
    out_cmd_ids[0] = kCrashHandlerInstallCommandId;
    out_cmd_ids[1] = kCrashHandlerUninstallCommandId;
    out_cmd_ids[2] = kCrashExecutePrivateCommandId;
  }

  bool cmd(std::string& out_result, int cmd_id, int verb_level, void* addr, const void* vparam, int iparam) LOG_METHOD_OVERRIDE {
    (void)iparam;
    (void)vparam;
    (void)addr;
    (void)verb_level;
    out_result.clear();

    if (cmd_id == kCrashHandlerInstallCommandId) {
      install(logger_);
      return true;
    }
    if (cmd_id == kCrashHandlerUninstallCommandId) {
      uninstall(logger_);
      return true;
    }
    return cmd_id == kCrashExecutePrivateCommandId;
  }

  virtual bool attach(logger_interface* logger) LOG_METHOD_OVERRIDE { logger_ = logger; return true; }

  virtual void detach(logger_interface* logger) LOG_METHOD_OVERRIDE {
    // the handler must not outlive the logger it reports to
    uninstall(logger);
    logger_ = NULL;
  }

private:
  static logger_interface*& crash_logger() {
    static logger_interface* logger = NULL;
    return logger;
  }

  static std::string config_value(logger_interface* logger, const char* key, const char* default_value) {
    char buf[512];
    if (logger->get_config_param(key, buf, sizeof(buf)) && buf[0]) return buf;
    return default_value;
  }

  static void install(logger_interface* logger) {
    if (!logger) return;
    crash_logger() = logger;
    detail::platform::install_crash_handler(&on_crash, config_value(logger, "runtime_debugging::SymPath", ""));
  }

  static void uninstall(logger_interface* logger) {
    if (!logger || crash_logger() != logger) return;
    detail::platform::uninstall_crash_handler();
    crash_logger() = NULL;
  }

  static void on_crash(const detail::platform::crash_info& crash) {
    using namespace detail;
    logger_interface* logger_obj = crash_logger();
    if (!logger_obj) return;

    LOGOBJ_TEXT(logger_obj, logger_verbose_fatal, "%s", crash.description.c_str());
    logger_obj->flush(true);

    // loaded modules (modules_cmd) help to read the stack trace
    LOGOBJ_CMD(logger_obj, 0x1002, logger_verbose_fatal, NULL, 0);
    logger_obj->flush(true);

    LOGOBJ_TEXT(logger_obj, logger_verbose_fatal, "*** STACKTRACE ***\n%s*** END STACKTRACE ***", crash.stack_trace.c_str());
    logger_obj->flush(true);

    // live monitored objects (objmon_cmd)
    LOGOBJ_CMD(logger_obj, 0x1012, logger_verbose_fatal, NULL, 0);
    logger_obj->flush(true);

    if (platform::crash_dump_supported() && config_value(logger_obj, "crash_dump::CreateDumpFile", "1") != "0") {
      std::string path = config_value(logger_obj, "crash_dump::DumpPath", ".");
      if (atoi(config_value(logger_obj, "crash_dump::CreateDumpDirectory", "0").c_str()))
        utils::create_directory_path(path);

      int millisec = 0;
      struct tm now = utils::get_time(millisec);
      std::string dump_path = str::stringformat(
          "%s%s%s__%.4d_%.2d_%.2d__%.2d_%.2d_%.2d.dmp", path.c_str(), utils::get_path_separator().c_str(),
          config_value(logger_obj, "crash_dump::DumpName", "crashdump").c_str(), now.tm_year + 1900, now.tm_mon + 1,
          now.tm_mday, now.tm_hour, now.tm_min, now.tm_sec);

      std::string error;
      if (platform::write_crash_dump(crash, dump_path, error))
        LOGOBJ_TEXT(logger_obj, logger_verbose_info, "Minidump created: %s", dump_path.c_str());
      else
        LOGOBJ_TEXT(logger_obj, logger_verbose_error, "Cannot create minidump %s: %s", dump_path.c_str(), error.c_str());
    }
    logger_obj->flush(true);

#if LOG_SHOW_MESSAGE_ON_FATAL_CRASH
    platform::debug_output((crash.description + "\n").c_str());
#endif  // LOG_SHOW_MESSAGE_ON_FATAL_CRASH

    if (config_value(logger_obj, "crash_dump::ExitAppOnCrash", "0") == "1")
      platform::terminate_after_crash(crash.description,
                                      config_value(logger_obj, "crash_dump::ShowMessageOnCrash", "0") == "1");
  }

  std::string plugin_name_;
  logger_interface* logger_;
};

class logger_crashhandler_command_plugin_factory : public logger_plugin_default_factory<logger_crashhandler_command_plugin> {
public:
  logger_crashhandler_command_plugin_factory()
    : logger_plugin_default_factory<logger_crashhandler_command_plugin>("crashhandler_cmd", kLogPluginTypeCommand) {}
  virtual ~logger_crashhandler_command_plugin_factory() LOG_METHOD_OVERRIDE {}
};

}//namespace logging

#endif /*LOGGER_CRASHHANDLER_COMMAND_PLUGIN*/
