#ifndef LOGGER_PLATFORM_CRASH_WINDOWS_HEADER
#define LOGGER_PLATFORM_CRASH_WINDOWS_HEADER

#include <log/platform/crash.h>

#include <windows.h>
#include <dbghelp.h>

#include <stdio.h>

namespace logging {
namespace detail {
inline namespace LOG_ABI_NAMESPACE {
namespace platform {
namespace win {

struct crash_handler_state {
  crash_callback callback;
  LPTOP_LEVEL_EXCEPTION_FILTER previous_filter;
  LONG active;  // the handler is running, a crash inside it goes straight to the previous filter
  char symbol_path[MAX_PATH];
};

/** Plain static storage: usable while the process is falling apart, never shows up as a leak. */
inline crash_handler_state& crash_state() {
  static crash_handler_state state = {NULL, NULL, 0, {0}};
  return state;
}

inline LONG WINAPI crash_exception_filter(EXCEPTION_POINTERS* exception) {
  crash_handler_state& state = crash_state();
  LPTOP_LEVEL_EXCEPTION_FILTER previous = state.previous_filter;

  if (state.callback && InterlockedExchange(&state.active, 1) == 0) {
    EXCEPTION_RECORD* record = exception->ExceptionRecord;
    char text[512];
    snprintf(text, sizeof(text),
             "*** Unhandled Exception!\n"
             "   Exception code: 0x%.8lX (%s)\n"
             "   Exception flags: %lu\n"
             "   Exception address: %p\n",
             static_cast<unsigned long>(record->ExceptionCode), exception_code_text(record->ExceptionCode),
             static_cast<unsigned long>(record->ExceptionFlags), record->ExceptionAddress);

    crash_info crash;
    crash.description = text;
    crash.stack_trace = stack_trace(NULL, *exception->ContextRecord, 0, state.symbol_path);
    crash.native_context = exception;
    state.callback(crash);
    InterlockedExchange(&state.active, 0);
  }

  return previous ? previous(exception) : EXCEPTION_CONTINUE_SEARCH;
}

inline BOOL CALLBACK minidump_callback(PVOID, const PMINIDUMP_CALLBACK_INPUT input, PMINIDUMP_CALLBACK_OUTPUT output) {
  if (!input || !output) return FALSE;
  switch (input->CallbackType) {
    case IncludeModuleCallback:
    case IncludeThreadCallback:
    case ModuleCallback:
    case ThreadCallback:
    case ThreadExCallback:
    case MemoryCallback:
      return TRUE;
    default:
      return FALSE;
  }
}

}  // namespace win

inline void install_crash_handler(crash_callback callback, const std::string& symbol_path) {
  win::crash_handler_state& state = win::crash_state();
  snprintf(state.symbol_path, sizeof(state.symbol_path), "%s", symbol_path.c_str());
  state.callback = callback;

  LPTOP_LEVEL_EXCEPTION_FILTER previous = SetUnhandledExceptionFilter(win::crash_exception_filter);
  if (previous != win::crash_exception_filter) state.previous_filter = previous;
}

inline void uninstall_crash_handler() {
  win::crash_handler_state& state = win::crash_state();
  if (!state.callback) return;

  LPTOP_LEVEL_EXCEPTION_FILTER current = SetUnhandledExceptionFilter(state.previous_filter);
  if (current != win::crash_exception_filter) SetUnhandledExceptionFilter(current);  // not ours any more
  state.callback = NULL;
  state.previous_filter = NULL;
}

inline bool crash_dump_supported() { return true; }

inline bool write_crash_dump(const crash_info& crash, const std::string& file_path, std::string& error) {
  HANDLE file = CreateFileA(file_path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                            FILE_ATTRIBUTE_NORMAL, NULL);
  char text[128];
  if (file == INVALID_HANDLE_VALUE) {
    snprintf(text, sizeof(text), "cannot create file, error %lu", static_cast<unsigned long>(GetLastError()));
    error = text;
    return false;
  }

  MINIDUMP_EXCEPTION_INFORMATION exception_info;
  exception_info.ThreadId = GetCurrentThreadId();
  exception_info.ExceptionPointers = static_cast<EXCEPTION_POINTERS*>(crash.native_context);
  exception_info.ClientPointers = FALSE;

  MINIDUMP_CALLBACK_INFORMATION callback_info;
  callback_info.CallbackRoutine = reinterpret_cast<MINIDUMP_CALLBACK_ROUTINE>(win::minidump_callback);
  callback_info.CallbackParam = NULL;

  MINIDUMP_TYPE type = static_cast<MINIDUMP_TYPE>(MiniDumpNormal | MiniDumpWithHandleData | MiniDumpWithThreadInfo |
                                                  MiniDumpWithUnloadedModules);

  BOOL written = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file, type,
                                   crash.native_context ? &exception_info : NULL, NULL, &callback_info);
  if (!written) {
    snprintf(text, sizeof(text), "MiniDumpWriteDump failed, error %lu", static_cast<unsigned long>(GetLastError()));
    error = text;
  }
  CloseHandle(file);
  return written != FALSE;
}

inline void terminate_after_crash(const std::string& message, bool show_message) {
  if (show_message) FatalAppExitA(0, message.c_str());
  ExitProcess(static_cast<UINT>(-1));
}

}  // namespace platform
}  // namespace LOG_ABI_NAMESPACE
}  // namespace detail
}  // namespace logging

#endif /*LOGGER_PLATFORM_CRASH_WINDOWS_HEADER*/
