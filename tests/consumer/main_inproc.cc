// Consumer of crosslogger::crosslogger in inproc mode.
#include <log/logger.h>
#include <log/plugins/logger_register_builtin_plugin.h>

DEFINE_LOGGER_OWNER_DEFAULT();

int main() {
  LOG_SET_CONFIG_PARAM("logger::LogSysInfo", "0");
  LOG_INFO("consumer %d", 1);
  LOG_SHUTDOWN();
  LOG_INFO("ignored after shutdown");
  return 0;
}
