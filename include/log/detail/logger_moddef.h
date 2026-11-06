// Loaded binaries (exe, dll, so, dylib): which one contains an address, what is loaded.
// module_entry_t is declared in platform/api.h.

#ifndef LOGGER_MODULE_DEFINITION_HEADER
#define LOGGER_MODULE_DEFINITION_HEADER

#include <log/logger_config.h>
#include <log/logger_pdetect.h>
#include <log/logger_sysinclib.h>
#include <log/platform/platform.h>

#include <list>
#include <string>

namespace logging {
namespace detail {

class module_definition {
 public:
  /** Full path of the binary that contains the address, empty if none does. */
  static std::string module_name_by_addr(void* function_address) {
    module_entry_t module;
    if (!platform::query_module(function_address, module)) return std::string();
    return module.image_name;
  }

  /** Binary that contains the address, with version information where the platform has it. */
  static bool query_module(void* address, module_entry_t& module) { return platform::query_module(address, module); }

  static bool query_module_list(std::list<module_entry_t>& modules) { return platform::query_modules(modules); }
};

}  // namespace detail
}  // namespace logging

#endif /*LOGGER_MODULE_DEFINITION_HEADER*/
