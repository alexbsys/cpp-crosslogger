// Library loaded at run time. Built twice: as an ordinary module and, with
// LIB_B_OWNER=1, as the module that owns the shared logger.
#include "shared_test.h"

#if LIB_B_OWNER
DEFINE_LOGGER_OWNER_DEFAULT();
#else
DEFINE_LOGGER_DEFAULT();
#endif

namespace {

logging::logger_interface* initial_logger = NULL;

int init_module() {
  initial_logger = logging::_logger->get();
  LOG_INFO("lib_b init");
  return 0;
}

int module_initialized = init_module();

}  // namespace

SHARED_TEST_EXPORT logging::logger_interface* b_logger() { return logging::_logger->get(); }
SHARED_TEST_EXPORT logging::logger_interface* b_initial_logger() { return initial_logger; }
SHARED_TEST_EXPORT void b_log(const char* text) { LOG_INFO(text); }
