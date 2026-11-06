// Consumer built with LOG_ENABLED=0: every logging macro compiles to nothing.
#include <log/logger.h>
#include <log/logger_configure.h>
#include <log/plugins/logger_register_builtin_plugin.h>

DEFINE_LOGGER_OWNER_DEFAULT();

int main() {
  logging::configure(logging::config::tests().level("info"));
  LOG_SET_CONFIG_PARAM("logger::LogSysInfo", "0");
  LOG_INFO("consumer %d", 1);
  LOG_DEBUG("debug %s", "text");
  LOG_FLUSH();
  LOG_SHUTDOWN();
  return 0;
}
