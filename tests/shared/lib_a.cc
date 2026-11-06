// Linked library: configures the logger and writes to it before main().
#include "shared_test.h"

#include <stdio.h>

DEFINE_LOGGER_DEFAULT();

namespace {

logging::logger_interface* initial_logger = NULL;

int init_module() {
  using logging::detail::utils;
  std::string dir = logging::detail::platform::current_directory();
  std::string file = utils::get_process_file_name() + ".log";
  remove((dir + "/" + file).c_str());

  LOG_SET_CONFIG_PARAM("logger::LogSysInfo", "0");
  LOG_SET_CONFIG_PARAM("logger::Verbose", "255");
  LOG_SET_CONFIG_PARAM("logger::HdrFormat", "[$(module)]");
  LOG_SET_CONFIG_PARAM("file_output::LogPath", dir.c_str());
  LOG_SET_CONFIG_PARAM("file_output::LogFileName", file.c_str());
  LOG_SET_CONFIG_PARAM("file_output::FlushFileEveryWrite", "1");
  LOG_SET_CONFIG_PARAM("logger::LoadPlugins", "builtin file_output");
  initial_logger = logging::_logger->get();
  LOG_INFO("lib_a init");
  return 0;
}

int module_initialized = init_module();

}  // namespace

SHARED_TEST_EXPORT logging::logger_interface* a_logger() { return logging::_logger->get(); }
SHARED_TEST_EXPORT logging::logger_interface* a_initial_logger() { return initial_logger; }
SHARED_TEST_EXPORT void a_log(const char* text) { LOG_INFO(text); }
