
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, 
// BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. 
// IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, 
// OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, 
// OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, 
// OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF 
// THE POSSIBILITY OF SUCH DAMAGE.

// Client side of the logger DLL (LOG_USE_DLL). Add this file to the project if
// you use the logger from the separate DLL. DO NOT ADD BOTH LOGGER.CC AND THIS FILE.
//
// The __c_logger_* entry points start as loaders: the first call from any
// thread loads the library once and switches them to its functions; calls
// made meanwhile by other threads wait for the result. Without the library,
// and after LOG_SHUTDOWN, the entry points are no-ops. The library is never
// unloaded, another thread may still be inside it.

#if !defined(_WIN32) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE  // dladdr
#endif

#include <log/logger.h>

#include <stdlib.h>
#include <string.h>

#if LOG_USE_DLL && !LOG_THIS_IS_DLL

#if LOG_ENABLED

#ifdef LOG_PLATFORM_WINDOWS
#  include <windows.h>
#else  // LOG_PLATFORM_WINDOWS
#  include <dlfcn.h>
#  include <pthread.h>
#  include <sched.h>
#  include <unistd.h>
#  ifdef LOG_PLATFORM_MAC
#    include <mach-o/dyld.h>
#  endif  // LOG_PLATFORM_MAC
#endif  // LOG_PLATFORM_WINDOWS

/////////////////////////////// library name ///////////////////////////////

#ifndef LOG_DLL_NAME
#  if defined(LOG_PLATFORM_WINDOWS)
#    define LOG_DLL_NAME "logger_dll.dll"
#  elif defined(LOG_PLATFORM_ANDROID) && defined(LOG_PLATFORM_64BIT)
#    define LOG_DLL_NAME "liblogger_dll_arm64-v8a.so"
#  elif defined(LOG_PLATFORM_ANDROID)
#    define LOG_DLL_NAME "liblogger_dll_armeabi-v7a.so"
#  elif defined(LOG_PLATFORM_MAC)
#    define LOG_DLL_NAME "liblogger_dll.dylib"
#  else
#    define LOG_DLL_NAME "liblogger_dll.so"
#  endif
#endif  // LOG_DLL_NAME

// tried when LOG_DLL_NAME is not found
#ifndef LOG_DLL_ALT_NAMES
#  if defined(LOG_PLATFORM_WINDOWS)
#    define LOG_DLL_ALT_NAMES "liblogger_dll.dll"  // MinGW builds
#  elif defined(LOG_PLATFORM_ANDROID)
#    define LOG_DLL_ALT_NAMES "liblogger_dll_arm64-v8a.so", "liblogger_dll_armeabi-v7a.so", "liblogger_dll.so"
#  else
#    define LOG_DLL_ALT_NAMES "liblogger_dll.so"
#  endif
#endif  // LOG_DLL_ALT_NAMES

////////////////////////////////// atomics //////////////////////////////////

#ifdef LOG_PLATFORM_WINDOWS
typedef LONG loader_state_t;
#  define LOADER_CAS(p, from, to) (InterlockedCompareExchange((p), (to), (from)) == (from))
#  define LOADER_LOAD(p) InterlockedCompareExchange((p), 0, 0)
#  define LOADER_STORE(p, v) InterlockedExchange((p), (v))
#  define LOADER_YIELD() SwitchToThread()
#  define LOADER_SET(slot, fn) InterlockedExchangePointer((PVOID volatile*)&(slot), (PVOID)(fn))
#else  // LOG_PLATFORM_WINDOWS
typedef long loader_state_t;
static int loader_cas(volatile loader_state_t* p, loader_state_t from, loader_state_t to) {
  return __atomic_compare_exchange_n(p, &from, to, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
}
#  define LOADER_CAS(p, from, to) loader_cas((p), (from), (to))
#  define LOADER_LOAD(p) __atomic_load_n((p), __ATOMIC_ACQUIRE)
#  define LOADER_STORE(p, v) __atomic_store_n((p), (v), __ATOMIC_RELEASE)  // publishes the dll table
#  define LOADER_YIELD() sched_yield()
#  define LOADER_SET(slot, fn) __atomic_store_n(&(slot), (fn), __ATOMIC_RELEASE)
#endif  // LOG_PLATFORM_WINDOWS

enum { kNotLoaded = 0, kLoading = 1, kLoaded = 2, kNoLibrary = 3, kShutDown = 4 };

static volatile loader_state_t loader_state = kNotLoaded;
void* __logger_dll_handle = NULL;

// set only in the thread that loads the library, so waiting threads never read it
#ifdef _MSC_VER
static __declspec(thread) int this_thread_is_loading;
#else  // _MSC_VER
static __thread int this_thread_is_loading;
#endif  // _MSC_VER
#define LOADER_THIS_THREAD_IS_LOADING() (this_thread_is_loading != 0)
#define LOADER_MARK_LOADING_THREAD() (this_thread_is_loading = 1)

//////////////////////////////// entry points ////////////////////////////////

typedef void(LOG_CDECL* log_fn)(void*, int, void*, const char*, const char*, int, const char*, ...);
typedef void(LOG_CDECL* log_args_fn)(void*, int, void*, const char*, const char*, int, const char*, va_list);
typedef void(LOG_CDECL* log_cmd_fn)(void*, int, int, void*, const char*, const char*, int, const void*, int);
typedef void(LOG_CDECL* log_cmd_args_fn)(void*, int, int, void*, const char*, const char*, int, const void*, int,
                                         va_list);
typedef void(LOG_CDECL* set_thread_name_fn)(void*, const char*);
typedef void(LOG_CDECL* set_config_param_fn)(void*, const char*, const char*);
typedef int(LOG_CDECL* get_config_param_fn)(void*, const char*, char*, int);
typedef void(LOG_CDECL* logobj_fn)(void*);
typedef void(LOG_CDECL* dump_state_fn)(void*, int);
typedef int(LOG_CDECL* logobj_ptr_fn)(void*, void*);
typedef void(LOG_CDECL* shutdown_fn)(void);
typedef unsigned int(LOG_CDECL* get_version_fn)(void*);
typedef int(LOG_CDECL* is_master_fn)(void*);
typedef void*(LOG_CDECL* get_logger_fn)(void);

// functions of the loaded library, complete once loader_state is kLoaded
static struct {
  log_args_fn log_args;
  log_cmd_fn log_cmd;
  log_cmd_args_fn log_cmd_args;
  set_thread_name_fn set_current_thread_name;
  set_config_param_fn set_config_param;
  get_config_param_fn get_config_param;
  logobj_fn reload_config;
  dump_state_fn dump_state;
  logobj_ptr_fn register_plugin_factory;
  logobj_ptr_fn unregister_plugin_factory;
  logobj_ptr_fn attach_plugin;
  logobj_ptr_fn detach_plugin;
  logobj_fn flush;
  shutdown_fn shutdown;
  get_version_fn get_version;
  is_master_fn is_master;
  get_logger_fn get_logger;
} dll;

static int logger_dll_ready(void);

/////////////////////////////////// no-ops ///////////////////////////////////

static void LOG_CDECL log_noop(void* logobj, int verbose_level, void* caller_addr, const char* function,
                               const char* file, int line, const char* format, ...) {
  (void)logobj, (void)verbose_level, (void)caller_addr, (void)function, (void)file, (void)line, (void)format;
}
static void LOG_CDECL log_args_noop(void* logobj, int verbose_level, void* caller_addr, const char* function,
                                    const char* file, int line, const char* format, va_list args) {
  (void)logobj, (void)verbose_level, (void)caller_addr, (void)function, (void)file, (void)line, (void)format;
  (void)args;
}
static void LOG_CDECL log_cmd_noop(void* logobj, int cmd_id, int verbose_level, void* caller_addr,
                                   const char* function, const char* file, int line, const void* vparam,
                                   int iparam) {
  (void)logobj, (void)cmd_id, (void)verbose_level, (void)caller_addr, (void)function, (void)file, (void)line;
  (void)vparam, (void)iparam;
}
static void LOG_CDECL log_cmd_args_noop(void* logobj, int cmd_id, int verbose_level, void* caller_addr,
                                        const char* function, const char* file, int line, const void* vparam,
                                        int iparam, va_list args) {
  (void)logobj, (void)cmd_id, (void)verbose_level, (void)caller_addr, (void)function, (void)file, (void)line;
  (void)vparam, (void)iparam, (void)args;
}
static void LOG_CDECL set_current_thread_name_noop(void* logobj, const char* name) { (void)logobj, (void)name; }
static void LOG_CDECL set_config_param_noop(void* logobj, const char* key, const char* value) {
  (void)logobj, (void)key, (void)value;
}
static int LOG_CDECL get_config_param_noop(void* logobj, const char* key, char* value, int buffer_size) {
  (void)logobj, (void)key;
  if (value && buffer_size > 0) value[0] = 0;
  return 0;
}
static void LOG_CDECL logobj_noop(void* logobj) { (void)logobj; }
static void LOG_CDECL dump_state_noop(void* logobj, int verbose_level) { (void)logobj, (void)verbose_level; }
static int LOG_CDECL logobj_ptr_noop(void* logobj, void* p) {
  (void)logobj, (void)p;
  return 0;
}
static unsigned int LOG_CDECL get_version_noop(void* logobj) {
  (void)logobj;
  return 0;
}
static int LOG_CDECL is_master_noop(void* logobj) {
  (void)logobj;
  return 0;
}
static void* LOG_CDECL get_logger_noop(void) { return NULL; }

////////////////////////////////// loaders //////////////////////////////////

static void LOG_CDECL log_loader(void* logobj, int verbose_level, void* caller_addr, const char* function,
                                 const char* file, int line, const char* format, ...) {
  if (logger_dll_ready()) {
    va_list args;
    va_start(args, format);
    dll.log_args(logobj, verbose_level, caller_addr, function, file, line, format, args);
    va_end(args);
  }
}
static void LOG_CDECL log_args_loader(void* logobj, int verbose_level, void* caller_addr, const char* function,
                                      const char* file, int line, const char* format, va_list args) {
  if (logger_dll_ready()) dll.log_args(logobj, verbose_level, caller_addr, function, file, line, format, args);
}
static void LOG_CDECL log_cmd_loader(void* logobj, int cmd_id, int verbose_level, void* caller_addr,
                                     const char* function, const char* file, int line, const void* vparam,
                                     int iparam) {
  if (logger_dll_ready()) dll.log_cmd(logobj, cmd_id, verbose_level, caller_addr, function, file, line, vparam, iparam);
}
static void LOG_CDECL log_cmd_args_loader(void* logobj, int cmd_id, int verbose_level, void* caller_addr,
                                          const char* function, const char* file, int line, const void* vparam,
                                          int iparam, va_list args) {
  if (logger_dll_ready())
    dll.log_cmd_args(logobj, cmd_id, verbose_level, caller_addr, function, file, line, vparam, iparam, args);
}
static void LOG_CDECL set_current_thread_name_loader(void* logobj, const char* name) {
  if (logger_dll_ready()) dll.set_current_thread_name(logobj, name);
}
static void LOG_CDECL set_config_param_loader(void* logobj, const char* key, const char* value) {
  if (logger_dll_ready()) dll.set_config_param(logobj, key, value);
}
static int LOG_CDECL get_config_param_loader(void* logobj, const char* key, char* value, int buffer_size) {
  if (logger_dll_ready()) return dll.get_config_param(logobj, key, value, buffer_size);
  return get_config_param_noop(logobj, key, value, buffer_size);
}
static void LOG_CDECL reload_config_loader(void* logobj) {
  if (logger_dll_ready()) dll.reload_config(logobj);
}
static void LOG_CDECL dump_state_loader(void* logobj, int verbose_level) {
  if (logger_dll_ready()) dll.dump_state(logobj, verbose_level);
}
static int LOG_CDECL register_plugin_factory_loader(void* logobj, void* factory) {
  return logger_dll_ready() ? dll.register_plugin_factory(logobj, factory) : 0;
}
static int LOG_CDECL unregister_plugin_factory_loader(void* logobj, void* factory) {
  return logger_dll_ready() ? dll.unregister_plugin_factory(logobj, factory) : 0;
}
static int LOG_CDECL attach_plugin_loader(void* logobj, void* plugin) {
  return logger_dll_ready() ? dll.attach_plugin(logobj, plugin) : 0;
}
static int LOG_CDECL detach_plugin_loader(void* logobj, void* plugin) {
  return logger_dll_ready() ? dll.detach_plugin(logobj, plugin) : 0;
}
static void LOG_CDECL flush_loader(void* logobj) {
  if (logger_dll_ready()) dll.flush(logobj);
}
static unsigned int LOG_CDECL get_version_loader(void* logobj) {
  return logger_dll_ready() ? dll.get_version(logobj) : 0;
}
static int LOG_CDECL is_master_loader(void* logobj) { return logger_dll_ready() ? dll.is_master(logobj) : 0; }
static void* LOG_CDECL get_logger_loader(void) { return logger_dll_ready() ? dll.get_logger() : NULL; }

static void switch_to_noops(void);

// Always this one, also once loaded: LOG_SHUTDOWN is final, later calls are no-ops.
static void LOG_CDECL shutdown_entry(void) {
  for (;;) {
    loader_state_t state = LOADER_LOAD(&loader_state);
    if (state == kShutDown) return;
    if (state == kLoading) {
      if (LOADER_THIS_THREAD_IS_LOADING()) return;  // from inside the library load, ignored
      LOADER_YIELD();
      continue;
    }
    if (LOADER_CAS(&loader_state, state, kShutDown)) {
      switch_to_noops();
      if (state == kLoaded && dll.shutdown) dll.shutdown();
      return;
    }
  }
}

log_fn __c_logger_log = &log_loader;
log_args_fn __c_logger_log_args = &log_args_loader;
log_cmd_fn __c_logger_log_cmd = &log_cmd_loader;
log_cmd_args_fn __c_logger_log_cmd_args = &log_cmd_args_loader;
set_thread_name_fn __c_logger_set_current_thread_name = &set_current_thread_name_loader;
set_config_param_fn __c_logger_set_config_param = &set_config_param_loader;
get_config_param_fn __c_logger_get_config_param = &get_config_param_loader;
logobj_fn __c_logger_reload_config = &reload_config_loader;
dump_state_fn __c_logger_dump_state = &dump_state_loader;
logobj_ptr_fn __c_logger_register_plugin_factory = &register_plugin_factory_loader;
logobj_ptr_fn __c_logger_unregister_plugin_factory = &unregister_plugin_factory_loader;
logobj_ptr_fn __c_logger_attach_plugin = &attach_plugin_loader;
logobj_ptr_fn __c_logger_detach_plugin = &detach_plugin_loader;
logobj_fn __c_logger_flush = &flush_loader;
shutdown_fn __c_logger_shutdown = &shutdown_entry;
get_version_fn c_logger_get_version = &get_version_loader;
is_master_fn c_logger_is_master = &is_master_loader;
get_logger_fn __c_logger_get_logger = &get_logger_loader;

static void switch_to_noops(void) {
  LOADER_SET(__c_logger_log, &log_noop);
  LOADER_SET(__c_logger_log_args, &log_args_noop);
  LOADER_SET(__c_logger_log_cmd, &log_cmd_noop);
  LOADER_SET(__c_logger_log_cmd_args, &log_cmd_args_noop);
  LOADER_SET(__c_logger_set_current_thread_name, &set_current_thread_name_noop);
  LOADER_SET(__c_logger_set_config_param, &set_config_param_noop);
  LOADER_SET(__c_logger_get_config_param, &get_config_param_noop);
  LOADER_SET(__c_logger_reload_config, &logobj_noop);
  LOADER_SET(__c_logger_dump_state, &dump_state_noop);
  LOADER_SET(__c_logger_register_plugin_factory, &logobj_ptr_noop);
  LOADER_SET(__c_logger_unregister_plugin_factory, &logobj_ptr_noop);
  LOADER_SET(__c_logger_attach_plugin, &logobj_ptr_noop);
  LOADER_SET(__c_logger_detach_plugin, &logobj_ptr_noop);
  LOADER_SET(__c_logger_flush, &logobj_noop);
  LOADER_SET(c_logger_get_version, &get_version_noop);
  LOADER_SET(c_logger_is_master, &is_master_noop);
  LOADER_SET(__c_logger_get_logger, &get_logger_noop);
}

static void switch_to_library(void) {
  LOADER_SET(__c_logger_log_args, dll.log_args);
  LOADER_SET(__c_logger_log, &log_loader);  // dll.log_args behind it, the variadic export is optional
  LOADER_SET(__c_logger_log_cmd, dll.log_cmd);
  LOADER_SET(__c_logger_log_cmd_args, dll.log_cmd_args);
  LOADER_SET(__c_logger_set_current_thread_name, dll.set_current_thread_name);
  LOADER_SET(__c_logger_set_config_param, dll.set_config_param);
  LOADER_SET(__c_logger_get_config_param, dll.get_config_param);
  LOADER_SET(__c_logger_reload_config, dll.reload_config);
  LOADER_SET(__c_logger_dump_state, dll.dump_state);
  LOADER_SET(__c_logger_register_plugin_factory, dll.register_plugin_factory);
  LOADER_SET(__c_logger_unregister_plugin_factory, dll.unregister_plugin_factory);
  LOADER_SET(__c_logger_attach_plugin, dll.attach_plugin);
  LOADER_SET(__c_logger_detach_plugin, dll.detach_plugin);
  LOADER_SET(__c_logger_flush, dll.flush);
  LOADER_SET(c_logger_get_version, dll.get_version);
  LOADER_SET(c_logger_is_master, dll.is_master);
  LOADER_SET(__c_logger_get_logger, dll.get_logger);
}

/////////////////////////////////// loading ///////////////////////////////////

#ifdef LOG_PLATFORM_WINDOWS
#  define LOADER_SYMBOL(handle, name) ((void*)GetProcAddress((HMODULE)(handle), (name)))

static void* open_library(const char* name) { return (void*)LoadLibraryA(name); }

static void* open_library_anywhere(const char* name) {
  // the executable's directory comes first in the default search order
  return open_library(name);
}
#else  // LOG_PLATFORM_WINDOWS
#  define LOADER_SYMBOL(handle, name) dlsym((handle), (name))

static void* open_library(const char* path) { return dlopen(path, RTLD_NOW); }

static void* open_in_directory_of(const char* file, const char* name) {
  char path[1024];
  const char* slash = file ? strrchr(file, '/') : NULL;
  size_t dir_len = slash ? (size_t)(slash - file + 1) : 0;
  if (!dir_len || dir_len + strlen(name) + 1 > sizeof(path)) return NULL;
  memcpy(path, file, dir_len);
  strcpy(path + dir_len, name);
  return open_library(path);
}

static void* open_library_anywhere(const char* name) {
  void* handle = NULL;
  char exe[1024];
  Dl_info self;

  if (strchr(name, '/')) return open_library(name);

  memset(exe, 0, sizeof(exe));
#  if defined(LOG_PLATFORM_MAC)
  {
    uint32_t size = sizeof(exe) - 1;
    if (_NSGetExecutablePath(exe, &size) != 0) exe[0] = 0;
  }
#  elif defined(LOG_SELF_PROC_LINK)
  if (readlink(LOG_SELF_PROC_LINK, exe, sizeof(exe) - 1) < 0) exe[0] = 0;
#  endif
  handle = open_in_directory_of(exe, name);

  // next to the module this loader is linked into
  if (!handle && dladdr((void*)&open_library_anywhere, &self) && self.dli_fname)
    handle = open_in_directory_of(self.dli_fname, name);

  if (!handle) handle = open_library(name);  // the system search path
  return handle;
}
#endif  // LOG_PLATFORM_WINDOWS

static int load_library(void) {
  static const char* const names[] = {LOG_DLL_NAME, LOG_DLL_ALT_NAMES};
  size_t i;
  void* handle = NULL;
  for (i = 0; i < sizeof(names) / sizeof(names[0]) && !handle; i++) handle = open_library_anywhere(names[i]);
  if (!handle) return 0;

  dll.log_args = (log_args_fn)LOADER_SYMBOL(handle, "__c_logger_log_args");
  dll.log_cmd = (log_cmd_fn)LOADER_SYMBOL(handle, "__c_logger_log_cmd");
  dll.log_cmd_args = (log_cmd_args_fn)LOADER_SYMBOL(handle, "__c_logger_log_cmd_args");
  if (!dll.log_args || !dll.log_cmd || !dll.log_cmd_args) return 0;  // not the logger; stays loaded, harmless

#define LOADER_OPTIONAL(field, type, symbol, fallback)          \
  dll.field = (type)LOADER_SYMBOL(handle, symbol);              \
  if (!dll.field) dll.field = (fallback)

  LOADER_OPTIONAL(set_current_thread_name, set_thread_name_fn, "__c_logger_set_current_thread_name",
                  &set_current_thread_name_noop);
  LOADER_OPTIONAL(set_config_param, set_config_param_fn, "__c_logger_set_config_param", &set_config_param_noop);
  LOADER_OPTIONAL(get_config_param, get_config_param_fn, "__c_logger_get_config_param", &get_config_param_noop);
  LOADER_OPTIONAL(reload_config, logobj_fn, "__c_logger_reload_config", &logobj_noop);
  LOADER_OPTIONAL(dump_state, dump_state_fn, "__c_logger_dump_state", &dump_state_noop);
  LOADER_OPTIONAL(register_plugin_factory, logobj_ptr_fn, "__c_logger_register_plugin_factory", &logobj_ptr_noop);
  LOADER_OPTIONAL(unregister_plugin_factory, logobj_ptr_fn, "__c_logger_unregister_plugin_factory",
                  &logobj_ptr_noop);
  LOADER_OPTIONAL(attach_plugin, logobj_ptr_fn, "__c_logger_attach_plugin", &logobj_ptr_noop);
  LOADER_OPTIONAL(detach_plugin, logobj_ptr_fn, "__c_logger_detach_plugin", &logobj_ptr_noop);
  LOADER_OPTIONAL(flush, logobj_fn, "__c_logger_flush", &logobj_noop);
  LOADER_OPTIONAL(get_version, get_version_fn, "c_logger_get_version", &get_version_noop);
  LOADER_OPTIONAL(is_master, is_master_fn, "c_logger_is_master", &is_master_noop);
  LOADER_OPTIONAL(get_logger, get_logger_fn, "__c_logger_get_logger", &get_logger_noop);
  dll.shutdown = (shutdown_fn)LOADER_SYMBOL(handle, "__c_logger_shutdown");
#undef LOADER_OPTIONAL

  __logger_dll_handle = handle;
  return 1;
}

/** 1 once the library is loaded; loads it on the first call, other threads wait. */
static int logger_dll_ready(void) {
  loader_state_t state = LOADER_LOAD(&loader_state);
  if (state == kLoaded) return 1;

  if (state == kNotLoaded && LOADER_CAS(&loader_state, kNotLoaded, kLoading)) {
    int loaded;
    LOADER_MARK_LOADING_THREAD();
    loaded = load_library();
    this_thread_is_loading = 0;
    if (loaded) {
      switch_to_library();
      LOADER_STORE(&loader_state, kLoaded);
      return 1;
    }
    switch_to_noops();
    LOADER_STORE(&loader_state, kNoLibrary);
    return 0;
  }

  // a call from inside the library load (e.g. its static initialization) is dropped
  if (state == kLoading && LOADER_THIS_THREAD_IS_LOADING()) return 0;
  while ((state = LOADER_LOAD(&loader_state)) == kLoading) LOADER_YIELD();
  return state == kLoaded;
}

int LOG_CDECL logger_load_dll() { return logger_dll_ready(); }

int LOG_CDECL logger_is_dll_loaded() { return LOADER_LOAD(&loader_state) == kLoaded; }

/** Kept for compatibility: the same as LOG_SHUTDOWN. */
void logger_restore_dummies() { shutdown_entry(); }

#endif  // LOG_ENABLED

#endif  // LOG_USE_DLL && !LOG_THIS_IS_DLL
