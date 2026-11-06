// POSIX call stack: _Unwind_Backtrace works with glibc, musl, bionic and Apple libc
// alike; symbols come from the dynamic symbol table via dladdr.
#ifndef LOGGER_PLATFORM_STACKTRACE_POSIX_HEADER
#define LOGGER_PLATFORM_STACKTRACE_POSIX_HEADER

#include <log/platform/stacktrace.h>

#include <cxxabi.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <unwind.h>

namespace logging {
namespace detail {
inline namespace LOG_ABI_NAMESPACE {
namespace platform {
namespace posix {

struct unwind_state {
  void** current;
  void** end;
};

inline _Unwind_Reason_Code unwind_callback(struct _Unwind_Context* context, void* arg) {
  unwind_state* state = static_cast<unwind_state*>(arg);
  uintptr_t pc = _Unwind_GetIP(context);
  if (pc) {
    if (state->current == state->end) return _URC_END_OF_STACK;
    *state->current++ = reinterpret_cast<void*>(pc);
  }
  return _URC_NO_REASON;
}

inline std::string demangle(const char* name) {
  int status = -1;
  char* demangled = __cxxabiv1::__cxa_demangle(name, NULL, NULL, &status);
  std::string result = (status == 0 && demangled) ? demangled : name;
  free(demangled);
  return result;
}

}  // namespace posix

inline std::string current_stack_trace(int skip_frames, const std::string& symbol_path) {
  (void)symbol_path;
  const int kMaxDepth = 256;
  void* trace[kMaxDepth];

  posix::unwind_state state;
  state.current = trace;
  state.end = trace + kMaxDepth;
  _Unwind_Backtrace(posix::unwind_callback, &state);

  int depth = static_cast<int>(state.current - trace);
  std::string result;
  char line[128];

  // frame 0 is this function
  for (int idx = 1 + (skip_frames > 0 ? skip_frames : 0), n = 0; idx < depth; idx++, n++) {
    snprintf(line, sizeof(line), " [%d] <-- (%p) ", n, trace[idx]);
    result += line;

    Dl_info info;
    if (!dladdr(trace[idx], &info)) {
      result += "??\n";
      continue;
    }

    result += info.dli_fname ? info.dli_fname : "??";
    if (info.dli_sname) {
      unsigned long offset = static_cast<unsigned long>(reinterpret_cast<uintptr_t>(trace[idx]) -
                                                        reinterpret_cast<uintptr_t>(info.dli_saddr));
      snprintf(line, sizeof(line), "+0x%lx", offset);
      result += ": " + posix::demangle(info.dli_sname) + line;
    }
    result += "\n";
  }
  return result;
}

inline std::string context_stack_trace(const void* context, int skip_frames, const std::string& symbol_path) {
  (void)context, (void)skip_frames, (void)symbol_path;
  return std::string();
}

inline const char* exception_code_text(unsigned long code) {
  (void)code;
  return "";
}

}  // namespace platform
}  // namespace LOG_ABI_NAMESPACE
}  // namespace detail
}  // namespace logging

#endif /*LOGGER_PLATFORM_STACKTRACE_POSIX_HEADER*/
