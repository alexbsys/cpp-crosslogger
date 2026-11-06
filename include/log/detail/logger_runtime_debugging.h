// Stack traces for the stacktrace, objmon and crashhandler plugins.
// Implementation is in platform/stacktrace.h.

#ifndef LOGGER_RUNTIME_DEBUGGING_HEADER
#define LOGGER_RUNTIME_DEBUGGING_HEADER

#include <log/logger_config.h>
#include <log/logger_pdetect.h>
#include <log/logger_sysinclib.h>

#include <log/platform/stacktrace.h>

#include <string>

namespace logging {
namespace detail {

class runtime_debugging {
 public:
  /** Stack of the calling thread without the ignore_functions innermost callers. */
  static void get_current_stack_trace_string(std::string* stack_trace, const std::string* config_sym_path,
                                             int ignore_functions) {
    std::string trace =
        platform::current_stack_trace(ignore_functions + 1, config_sym_path ? *config_sym_path : std::string());
    if (stack_trace) stack_trace->swap(trace);
  }

  static void get_current_stack_trace_string(std::string* stack_trace, int ignore_functions) {
    std::string trace = platform::current_stack_trace(ignore_functions + 1, std::string());
    if (stack_trace) stack_trace->swap(trace);
  }

  /** Name of a Windows exception code, empty on other systems. */
  static const char* get_system_expection_code_text(unsigned long exception_code) {
    return platform::exception_code_text(exception_code);
  }

  /** Stack described by an exception context (Windows CONTEXT*), empty on other systems. */
  static std::string get_stack_trace_string(const void* context, int ignore_functions = 0,
                                            const std::string& config_sym_path = std::string()) {
    return platform::context_stack_trace(context, ignore_functions, config_sym_path);
  }
};

}  // namespace detail
}  // namespace logging

#endif /*LOGGER_RUNTIME_DEBUGGING_HEADER*/
