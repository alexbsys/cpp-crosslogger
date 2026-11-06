#ifndef LOGGER_PLATFORM_CRASH_POSIX_HEADER
#define LOGGER_PLATFORM_CRASH_POSIX_HEADER

#include <log/platform/crash.h>

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#if defined(__APPLE__)
#include <sys/ucontext.h>  // <ucontext.h> demands _XOPEN_SOURCE, which hides Dl_info
#else
#include <ucontext.h>
#endif

namespace logging {
namespace detail {
inline namespace LOG_ABI_NAMESPACE {
namespace platform {
namespace posix {

struct crash_signal {
  int number;
  const char* name;
};

inline const crash_signal* crash_signals(size_t& count) {
  static const crash_signal kSignals[] = {
      {SIGSEGV, "SIGSEGV"}, {SIGBUS, "SIGBUS"}, {SIGFPE, "SIGFPE"},
      {SIGILL, "SIGILL"},   {SIGTRAP, "SIGTRAP"}, {SIGABRT, "SIGABRT"},
  };
  count = sizeof(kSignals) / sizeof(kSignals[0]);
  return kSignals;
}

const size_t kMaxCrashSignals = 8;

struct crash_handler_state {
  crash_callback callback;
  struct sigaction previous[kMaxCrashSignals];
  volatile sig_atomic_t active;
  char symbol_path[256];
};

/** Plain static storage: usable while the process is falling apart, never shows up as a leak. */
inline crash_handler_state& crash_state() {
  static crash_handler_state state;
  return state;
}

inline void* faulting_pc(void* context) {
  ucontext_t* uc = static_cast<ucontext_t*>(context);
  if (!uc) return NULL;
#if defined(__APPLE__)
#if defined(__x86_64__)
  return uc->uc_mcontext ? reinterpret_cast<void*>(uc->uc_mcontext->__ss.__rip) : NULL;
#elif defined(__aarch64__) || defined(__arm64__)
  return uc->uc_mcontext ? reinterpret_cast<void*>(__darwin_arm_thread_state64_get_pc(uc->uc_mcontext->__ss)) : NULL;
#else
  return NULL;
#endif
#elif defined(__linux__)
#if defined(__x86_64__)
  return reinterpret_cast<void*>(uc->uc_mcontext.gregs[REG_RIP]);
#elif defined(__i386__)
  return reinterpret_cast<void*>(uc->uc_mcontext.gregs[REG_EIP]);
#elif defined(__aarch64__)
  return reinterpret_cast<void*>(uc->uc_mcontext.pc);
#elif defined(__arm__)
  return reinterpret_cast<void*>(uc->uc_mcontext.arm_pc);
#else
  return NULL;
#endif
#else
  return NULL;
#endif
}

inline void crash_signal_handler(int sig, siginfo_t* info, void* context) {
  crash_handler_state& state = crash_state();

  size_t count = 0;
  const crash_signal* signals = crash_signals(count);
  size_t index = 0;
  while (index < count && signals[index].number != sig) index++;

  if (state.callback && !state.active) {
    state.active = 1;
    char text[256];
    snprintf(text, sizeof(text), "*** Got signal %d (%s), faulty address %p, from %p, ctx %p", sig,
             index < count ? signals[index].name : "OTHER", info ? info->si_addr : NULL, faulting_pc(context),
             context);

    crash_info crash;
    crash.description = text;
    crash.stack_trace = current_stack_trace(1, state.symbol_path);
    crash.native_context = context;
    state.callback(crash);
  }

  // Put the previous disposition back and return: a fault re-executes the instruction
  // and an abort() re-raises, so the previous handler or the default action takes over.
  if (index < count) {
    sigaction(sig, &state.previous[index], NULL);
  } else {
    signal(sig, SIG_DFL);
  }
  if (info && info->si_code <= 0) raise(sig);  // sent by kill()/raise(), would not repeat by itself
}

}  // namespace posix

inline void install_crash_handler(crash_callback callback, const std::string& symbol_path) {
  posix::crash_handler_state& state = posix::crash_state();
  snprintf(state.symbol_path, sizeof(state.symbol_path), "%s", symbol_path.c_str());
  bool installed = state.callback != NULL;
  state.callback = callback;
  if (installed) return;

  struct sigaction action;
  memset(&action, 0, sizeof(action));
  action.sa_sigaction = posix::crash_signal_handler;
  sigemptyset(&action.sa_mask);
  action.sa_flags = SA_SIGINFO;

  size_t count = 0;
  const posix::crash_signal* signals = posix::crash_signals(count);
  for (size_t i = 0; i < count && i < posix::kMaxCrashSignals; i++)
    sigaction(signals[i].number, &action, &state.previous[i]);
}

inline void uninstall_crash_handler() {
  posix::crash_handler_state& state = posix::crash_state();
  if (!state.callback) return;

  size_t count = 0;
  const posix::crash_signal* signals = posix::crash_signals(count);
  for (size_t i = 0; i < count && i < posix::kMaxCrashSignals; i++) {
    struct sigaction current;
    if (sigaction(signals[i].number, NULL, &current) == 0 && (current.sa_flags & SA_SIGINFO) &&
        current.sa_sigaction == posix::crash_signal_handler)
      sigaction(signals[i].number, &state.previous[i], NULL);
  }
  state.callback = NULL;
}

inline bool crash_dump_supported() { return false; }

inline bool write_crash_dump(const crash_info& crash, const std::string& file_path, std::string& error) {
  (void)crash;
  (void)file_path;
  error = "crash dumps are not supported on this platform";
  return false;
}

inline void terminate_after_crash(const std::string& message, bool show_message) {
  if (show_message) debug_output((message + "\n").c_str());
  _exit(-1);
}

}  // namespace platform
}  // namespace LOG_ABI_NAMESPACE
}  // namespace detail
}  // namespace logging

#endif /*LOGGER_PLATFORM_CRASH_POSIX_HEADER*/
