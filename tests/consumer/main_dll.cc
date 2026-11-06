// Consumer of crosslogger::crosslogger in dll mode: logger_dll has to be found next to the executable.
#include <log/logger.h>

#include <stdio.h>

int main() {
  LOG_SET_CONFIG_PARAM("logger::LogSysInfo", "0");
  LOG_INFO("consumer dll %d", 1);
  unsigned version = LOG_GET_VERSION();
  LOG_SHUTDOWN();
  printf("logger version %u\n", version);
  return version ? 0 : 1;
}
