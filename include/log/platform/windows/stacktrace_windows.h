// Win32 call stack: StackWalk64 over a captured CONTEXT, symbols from dbghelp (PDB).
#ifndef LOGGER_PLATFORM_STACKTRACE_WINDOWS_HEADER
#define LOGGER_PLATFORM_STACKTRACE_WINDOWS_HEADER

#include <log/platform/stacktrace.h>

#include <windows.h>
#include <dbghelp.h>

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <mutex>

#ifdef LOG_COMPILER_MSVC
#pragma comment(lib, "dbghelp.lib")
#endif /*LOG_COMPILER_MSVC*/

namespace logging {
namespace detail {
inline namespace LOG_ABI_NAMESPACE {
namespace platform {
namespace win {

/** dbghelp is single threaded and process wide. */
inline std::mutex& dbghelp_mutex() {
  static std::mutex* mutex = new std::mutex();  // never destroyed, crash handlers run during exit
  return *mutex;
}

inline std::string environment_variable(const char* name) {
  char buffer[MAX_PATH * 4];
  DWORD len = GetEnvironmentVariableA(name, buffer, sizeof(buffer));
  return (len && len < sizeof(buffer)) ? std::string(buffer, len) : std::string();
}

inline std::string symbol_search_path(const std::string& symbol_path) {
  const char* kPdbSubdir = "\\pdb";
  std::string exe_dir = module_file_name(NULL);
  exe_dir = exe_dir.substr(0, exe_dir.find_last_of("\\/"));

  std::string dirs[] = {current_directory(), exe_dir, symbol_path};
  std::string result;
  for (size_t i = 0; i < sizeof(dirs) / sizeof(dirs[0]); i++) {
    if (dirs[i].empty()) continue;
    result += dirs[i] + ";" + dirs[i] + kPdbSubdir + ";";
  }

  const char* env_names[] = {"_NT_SYMBOL_PATH", "_NT_ALTERNATE_SYMBOL_PATH", "SYSTEMROOT"};
  for (size_t i = 0; i < sizeof(env_names) / sizeof(env_names[0]); i++) {
    std::string value = environment_variable(env_names[i]);
    if (!value.empty()) result += value + ";";
  }

  if (!result.empty()) result.erase(result.size() - 1);
  return result;
}

/** Call with dbghelp_mutex held. */
inline void init_symbols(const std::string& symbol_path) {
  static bool initialized = false;
  if (initialized) return;
  initialized = true;

  HANDLE process = GetCurrentProcess();
  // fails if another copy of the logger (or the application) already did it, symbols work anyway
  SymInitialize(process, symbol_search_path(symbol_path).c_str(), FALSE);

  DWORD options = SymGetOptions();
  options |= SYMOPT_LOAD_LINES;
  options &= ~(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
  SymSetOptions(options);

  std::list<module_entry_t> modules;
  query_modules(modules);
  for (std::list<module_entry_t>::const_iterator it = modules.begin(); it != modules.end(); ++it)
    SymLoadModule64(process, NULL, it->image_name.c_str(), it->module_name.c_str(),
                    static_cast<DWORD64>(it->base_address), it->size);
}

inline const char* symbol_type_text(int sym_type) {
  switch (sym_type) {
    case SymNone: return "-nosymbols-";
    case SymCoff: return "COFF";
    case SymCv: return "CV";
    case SymPdb: return "PDB";
    case SymExport: return "-exported-";
    case SymDeferred: return "-deferred-";
    case SymSym: return "SYM";
    default: return "unknown";
  }
}

inline std::string format(const char* fmt, ...) {
  char buffer[MAX_PATH * 2 + 64];
  va_list args;
  va_start(args, fmt);
  int len = vsnprintf(buffer, sizeof(buffer), fmt, args);
  va_end(args);
  if (len < 0) return std::string();
  return std::string(buffer, static_cast<size_t>(len) < sizeof(buffer) ? static_cast<size_t>(len) : sizeof(buffer) - 1);
}

/**
 * \brief  Walk the stack described by the context.
 * \param  thread  thread the context belongs to, NULL for the calling thread
 */
inline std::string stack_trace(HANDLE thread, const CONTEXT& context, int skip_frames, const std::string& symbol_path) {
  std::lock_guard<std::mutex> lock(dbghelp_mutex());
  init_symbols(symbol_path);

  HANDLE process = GetCurrentProcess();
  if (!thread) thread = GetCurrentThread();
  CONTEXT c = context;  // StackWalk64 modifies it

  STACKFRAME64 frame;
  memset(&frame, 0, sizeof(frame));
#if defined(_M_X64) || defined(__x86_64__)
  const DWORD machine = IMAGE_FILE_MACHINE_AMD64;
  frame.AddrPC.Offset = c.Rip;
  frame.AddrFrame.Offset = c.Rbp;
  frame.AddrStack.Offset = c.Rsp;
#elif defined(_M_ARM64) || defined(__aarch64__)
  const DWORD machine = IMAGE_FILE_MACHINE_ARM64;
  frame.AddrPC.Offset = c.Pc;
  frame.AddrFrame.Offset = c.Fp;
  frame.AddrStack.Offset = c.Sp;
#else
  const DWORD machine = IMAGE_FILE_MACHINE_I386;
  frame.AddrPC.Offset = c.Eip;
  frame.AddrFrame.Offset = c.Ebp;
  frame.AddrStack.Offset = c.Esp;
#endif
  frame.AddrPC.Mode = AddrModeFlat;
  frame.AddrFrame.Mode = AddrModeFlat;
  frame.AddrStack.Mode = AddrModeFlat;

  // debug CRT fills uninitialized stack with 0xCC
  const DWORD64 kUninitializedPc = sizeof(void*) == 8 ? 0xCCCCCCCCCCCCCCCCull : 0xCCCCCCCCull;

  char symbol_buffer[sizeof(IMAGEHLP_SYMBOL64) + MAX_PATH];
  IMAGEHLP_SYMBOL64* symbol = reinterpret_cast<IMAGEHLP_SYMBOL64*>(symbol_buffer);

  std::string result;
  for (int n = 0, printed = 0; StackWalk64(machine, process, thread, &frame, &c, NULL, SymFunctionTableAccess64,
                                           SymGetModuleBase64, NULL);
       n++) {
    if (n < skip_frames) continue;

    DWORD64 pc = frame.AddrPC.Offset;
    std::string line = format("[%d] <--", printed++);
    const char* sym_type = symbol_type_text(SymNone);
    std::string module_file;

    if (pc != 0 && pc != kUninitializedPc) {
      memset(symbol_buffer, 0, sizeof(symbol_buffer));
      symbol->SizeOfStruct = sizeof(IMAGEHLP_SYMBOL64);
      symbol->MaxNameLength = MAX_PATH;

      DWORD64 symbol_offset = 0;
      if (SymGetSymFromAddr64(process, pc, &symbol_offset, symbol)) {
        char short_name[MAX_PATH] = {0};
        char full_name[MAX_PATH] = {0};
        UnDecorateSymbolName(symbol->Name, short_name, MAX_PATH, UNDNAME_NAME_ONLY);
        UnDecorateSymbolName(symbol->Name, full_name, MAX_PATH, UNDNAME_COMPLETE);
        line += format(" %s +%lu bytes ", short_name[0] ? short_name : symbol->Name,
                       static_cast<unsigned long>(symbol_offset));
        if (full_name[0]) line += format("[FUNCTION: %s] ", full_name);
      }

      IMAGEHLP_LINE64 line_info;
      memset(&line_info, 0, sizeof(line_info));
      line_info.SizeOfStruct = sizeof(line_info);
      DWORD line_offset = 0;
      if (SymGetLineFromAddr64(process, pc, &line_offset, &line_info))
        line += format("[Line: %s(%lu) +%lu bytes] ", line_info.FileName,
                       static_cast<unsigned long>(line_info.LineNumber), static_cast<unsigned long>(line_offset));

      IMAGEHLP_MODULE64 module_info;
      memset(&module_info, 0, sizeof(module_info));
      module_info.SizeOfStruct = sizeof(module_info);
      if (SymGetModuleInfo64(process, pc, &module_info)) {
        line += format("[Mod:  %s, base: %llX] ", module_info.ModuleName,
                       static_cast<unsigned long long>(module_info.BaseOfImage));
        sym_type = symbol_type_text(module_info.SymType);
        module_file = module_info.LoadedImageName;
      } else {
        module_file = module_path(reinterpret_cast<const void*>(static_cast<uintptr_t>(pc)));
        if (!module_file.empty()) line += format("[DETECTED Mod:  %s] ", module_file.c_str());
      }
    }

    line += format("\n Offset: 0x%llX", static_cast<unsigned long long>(pc));
    line += format(" Sym:  type: %s, file: %s\n", sym_type, module_file.c_str());
    result += line;
  }
  return result;
}

inline const char* exception_code_text(DWORD code) {
  switch (code) {
    case EXCEPTION_ACCESS_VIOLATION: return "ACCESS VIOLATION";
    case EXCEPTION_ARRAY_BOUNDS_EXCEEDED: return "ARRAY BOUNDS EXCEEDED";
    case EXCEPTION_BREAKPOINT: return "BREAKPOINT";
    case EXCEPTION_DATATYPE_MISALIGNMENT: return "DATATYPE MISALIGNMENT";
    case EXCEPTION_FLT_DENORMAL_OPERAND: return "FLT DENORMAL OPERAND";
    case EXCEPTION_FLT_DIVIDE_BY_ZERO: return "FLT DIVIDE BY ZERO";
    case EXCEPTION_FLT_INEXACT_RESULT: return "FLT INEXACT RESULT";
    case EXCEPTION_FLT_INVALID_OPERATION: return "FLT INVALID OPERATION";
    case EXCEPTION_FLT_OVERFLOW: return "FLT OVERFLOW";
    case EXCEPTION_FLT_STACK_CHECK: return "FLT STACK CHECK";
    case EXCEPTION_FLT_UNDERFLOW: return "FLT UNDERFLOW";
    case EXCEPTION_ILLEGAL_INSTRUCTION: return "ILLEGAL INSTRUCTION";
    case EXCEPTION_IN_PAGE_ERROR: return "IN PAGE ERROR";
    case EXCEPTION_INT_DIVIDE_BY_ZERO: return "INT DIVIDE BY ZERO";
    case EXCEPTION_INT_OVERFLOW: return "INT OVERFLOW";
    case EXCEPTION_INVALID_DISPOSITION: return "INVALID DISPOSITION";
    case EXCEPTION_NONCONTINUABLE_EXCEPTION: return "NONCONTINUABLE EXCEPTION";
    case EXCEPTION_PRIV_INSTRUCTION: return "PRIV INSTRUCTION";
    case EXCEPTION_SINGLE_STEP: return "SINGLE STEP";
    case EXCEPTION_STACK_OVERFLOW: return "STACK OVERFLOW";
    case DBG_CONTROL_C: return "DBG CONTROL C ";
    default: return "<unkown exception>";
  }
}

}  // namespace win

// never inlined: the captured context has to be this function's frame
#if defined(LOG_COMPILER_MSVC)
__declspec(noinline)
#else
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wattributes"
__attribute__((noinline))
#endif
inline std::string current_stack_trace(int skip_frames, const std::string& symbol_path) {
  CONTEXT context;
  memset(&context, 0, sizeof(context));
  RtlCaptureContext(&context);
  // the captured context is inside this function, frame 0
  return win::stack_trace(NULL, context, 1 + (skip_frames > 0 ? skip_frames : 0), symbol_path);
}
#if !defined(LOG_COMPILER_MSVC)
#pragma GCC diagnostic pop
#endif

inline std::string context_stack_trace(const void* context, int skip_frames, const std::string& symbol_path) {
  if (!context) return std::string();
  return win::stack_trace(NULL, *static_cast<const CONTEXT*>(context), skip_frames, symbol_path);
}

inline const char* exception_code_text(unsigned long code) { return win::exception_code_text(code); }

}  // namespace platform
}  // namespace LOG_ABI_NAMESPACE
}  // namespace detail
}  // namespace logging

#endif /*LOGGER_PLATFORM_STACKTRACE_WINDOWS_HEADER*/
