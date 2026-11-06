# cpp-crosslogger

Cross-platform header-only C/C++ logger with runtime analysis functions.

## Platforms

- Windows (MSVC, MinGW)
- Linux, Cygwin, BSD and other POSIX systems
- macOS, iOS (static builds)
- Android

## Features

- Fast logging: the header template is compiled once, records can be written by a background thread
- `$(module)` in the header: the exe or library the call came from
- One logger for all modules of a process (exe and its dlls/shared objects, also of different logger versions)
- Several outputs at once: console, rotating files, your own plugins
- Configuration from code, INI files, the Windows registry and an environment variable
- Module list with file versions, system information at session start
- Stack traces with symbols, crash handler with dumps and crash info
- Object monitor (live instance counting) and hex dumps
- C API and an optional separate logger library (`logger_dll`)
- 32 and 64 bit

## Quick start

1. Add the library:

   ```cmake
   include(FetchContent)
   FetchContent_Declare(crosslogger GIT_REPOSITORY https://github.com/alexbsys/cpp-crosslogger.git GIT_TAG <tag>)
   FetchContent_MakeAvailable(crosslogger)

   target_link_libraries(my_app PRIVATE crosslogger::crosslogger)
   ```

   `add_subdirectory()` works the same way; after `cmake --install` the package is found with
   `find_package(crosslogger CONFIG REQUIRED)`.

2. Define the logger once per executable or library:

   ```cpp
   #include <log/logger.h>
   #include <log/plugins/logger_register_builtin_plugin.h>

   DEFINE_LOGGER_DEFAULT();
   ```

3. Configure and log:

   ```cpp
   #include <log/logger_configure.h>

   int main() {
     logging::configure(logging::config::desktop().level("debug"));
     LOG_INFO("Hello world! Ten: %d, string: %s!!", 10, "ABCDEFG");
     LOG_SHUTDOWN();
   }
   ```

## Integration modes

`CROSSLOGGER_MODE` selects how code linked with `crosslogger::crosslogger` gets the logger:

| Mode | What happens |
|------|--------------|
| `inproc` (default) | Header-only. The logger is compiled into every module that uses `DEFINE_LOGGER*`. |
| `dll` | The logger lives in `logger_dll`; modules reach it through a small loader. Ship `logger_dll` next to the executable. Without it all calls do nothing. |

Further options:

- `CROSSLOGGER_SHARED` (inproc, default `ON` except Apple): all modules of a process find and use one logger instance;
- `CROSSLOGGER_MULTITHREADED` (default `ON`): records are written by a background thread.

The definitions are `INTERFACE`, so every source of the consumer sees the same configuration.
Fine tuning is done with `LOG_*` macros, all documented in `include/log/logger_config.h`.

## Several modules, one logger

With `CROSSLOGGER_SHARED`, every module (exe, dll, so) calls `DEFINE_LOGGER*` and logs normally; they share one logger:

- The first module that logs creates the logger; the others use it.
- `DEFINE_LOGGER_OWNER(fn)` / `DEFINE_LOGGER_OWNER_DEFAULT()` makes a module the owner even if
  other modules logged first: the configuration, plugins and records move to it in order.
  Use it in the executable or the main library.
- A library may be unloaded at any time; a logger it created keeps working while others use it.
- `$(module)` in the header is always the module that made the call.

## Configuration

### From code

The typed builder writes the same keys you would set by hand:

```cpp
#include <log/logger_configure.h>

logging::configure(logging::config::desktop()     // or defaults(), tests(), embedded()
    .level("info")                                // fatal, error, warning, info, debug, or a mask
    .file("$(EXEDIR)/logs", "$(EXEFILENAME).log")
    .rotate(10 << 20, 10)                         // 10 MB, keep 10 files
    .ini("$(EXEDIR)/logger.ini")
    .crash_handler(true));
```

| Preset | Plugins and settings |
|--------|----------------------|
| `defaults()` | console |
| `desktop()` | console, file in `$(EXEDIR)/logs` rotated at 10 MB × 10, crash handler, stack traces |
| `tests()` | console, debug level, no system information |
| `embedded()` | console, info level, no system information |

`configure()` adds and changes settings; plugins loaded before stay loaded.

The classic macros keep working:

```cpp
LOG_SET_CONFIG_PARAM("logger::Verbose", "31");
LOG_SET_CONFIG_PARAM("logger::LoadPlugins", "builtin win_config_macro console_output file_output");
LOG_RELOAD_CONFIG();
```

### Keys

A key is `type:instance:name`, `type::name` or a plain `name`. A plugin looks its value up in
this order: `type:instance:name`, `type::name`, `logger::name`, `::name`, `name`, so a value in
the `logger` section is the default for every plugin.

Aliases and readable values work everywhere: from code, INI, registry and the environment.
`level = debug` becomes `Verbose = 31`, and `max_size = 10M` becomes `ScrollFileSize = 10485760`.

| Section | Key | Alias | Default | Meaning |
|---------|-----|-------|---------|---------|
| logger | `Verbose` | `level` | 31 | Records to write: mask or names (`fatal error warning info debug`, each includes the more severe ones; `all normal optimal mute`). Also per output: `file_output::level`. |
| logger | `HdrFormat` | `HeaderFormat`, `header` | see below | Record header template |
| logger | `LoadPlugins` | `plugins` | | Plugins to load, `type` or `type:instance`. Short names: `console file ini registry macros crash_handler stacktrace objmon modules binary exception` |
| logger | `LoadPluginsFromConfig` | | 1 | Use plugin lists from INI, registry and environment too |
| logger | `LogSysInfo` | `sys_info` | 1 | System information at session start |
| logger | `ProcessMacroInLogText` | | 0 | Expand `$(...)` in message texts |
| logger | `RegistryConfigPath` | `registry_path` | `HKCU\Software\$(EXEFILENAME)\Logging` | Registry key (Windows) |
| ini_config | `IniFilePaths` | `paths` | `.` | INI files separated by `;`, the first that parses is used |
| file_output | `LogPath` | `path` | `.` | Directory |
| file_output | `LogFileName` | `name` | `$(EXEFILENAME).log` | File name |
| file_output | `ScrollFileSize` | `max_size` | 0 | Rotate over this size (bytes, `K`, `M`, `G`); 0 never |
| file_output | `ScrollFileCount` | `max_files` | 0 | Rotated files to keep |
| file_output | `ScrollFileEveryRun` | `rotate_on_start` | 0 | Rotate at every start |
| file_output | `CreateLogDirectory` | `create_dir` | 1 | Create the directory |
| file_output | `FlushFileEveryWrite` | `flush` | 0 | Flush after every record |
| runtime_debugging | `SymPath` | `symbol_path` | `.` | Symbol path for stack traces (Windows) |
| objmon | `UseStacktrace` | `stacktrace` | 0 | Remember where monitored objects were created |
| crash_dump | `CreateDumpFile` | | 1 | Write a minidump on crash (Windows) |
| crash_dump | `DumpPath` | | `.` | Directory of crash dumps |
| crash_dump | `DumpName` | | `crashdump` | Dump file name prefix |
| crash_dump | `CreateDumpDirectory` | | 0 | Create `DumpPath` |
| crash_dump | `ExitAppOnCrash` | | 0 | Terminate right after the crash report |
| crash_dump | `ShowMessageOnCrash` | | 0 | Show the crash reason to the user when terminating |

The table lives in `include/log/core/config_keys.h`. If the logger or its built-in plugins never
read a key from a known section, the debugger output reports it (stderr on POSIX), and
`LOG_DUMP_STATE` marks it.

Values may use config macros: `$(EXEDIR) $(EXEFILENAME) $(MODULEDIR) $(MODULEFILENAME) $(CURRENTDIR) $(TEMPPATH)`,
and on Windows `$(USERAPPDATA) $(COMMONAPPDATA) $(DESKTOPDIR) $(SYSTEMPATH) $(WINDOWSPATH)`.

### Precedence

From lowest to highest: defaults, then config plugins in load order (INI, registry), then the
`CROSSLOGGER_CONFIG` environment variable, then values set from code.

```sh
CROSSLOGGER_CONFIG="level=debug;file_output::path=/tmp/logs" ./my_app
```

`LOG_DUMP_STATE(LOGGER_VERBOSE_INFO)` writes the effective configuration with the source of
every value (`[code]`, `[env]`, `[ini_config]`, ...), the loaded plugins and the factories.

### INI example

```ini
[logger]
level = info
header = [$(V)] $(dd).$(MM).$(yyyy) $(hh):$(mm):$(ss).$(ttt) [$(module)!$(function)]

[file_output]
path = $(EXEDIR)/logs
max_size = 10M
max_files = 10

[load]
console_output = 1
```

### Header template

The default is `[$(V)] $(dd).$(MM).$(yyyy) $(hh):$(mm):$(ss).$(ttt) [$(PID):$(TID)] [$(module)!$(function)]`.

The available tokens are:
- date and time: `$(yyyy) $(yy) $(MM) $(M) $(dd) $(d) $(hh) $(h) $(mm) $(m) $(ss) $(s) $(ttt) $(t)`;
- process and thread ids: `$(PID) $(TID)`;
- level name and value: `$(V) $(v)`;
- call site: `$(srcfile) $(line) $(function)`;
- calling module, as a name or a full path: `$(module) $(MODULE)`.

## Tags

`LOG_TAG_STYLE` is set per target or translation unit:

```cpp
// LOG_TAG_STYLE 0 (default): the tag is glued to the literal
#define LOGTAG "NET "
LOG_DEBUG(LOGTAG "connected %d", fd);

// LOG_TAG_STYLE 1: the tag is an argument, also a variable (like ESP_LOGx)
static const char* TAG = "NET";
LOG_DEBUG(TAG, "connected %d", fd);
```

Both styles produce identical output (`LOG_TAG_SEPARATOR`, default `" "`).

## Shutdown

`LOG_SHUTDOWN()` flushes and closes all outputs, releases plugins and factories and is final:
logging calls made afterwards, including those from static destructors and other threads, do nothing.

## Examples

### Code:
```
    LOG_INFO("Hello world! Ten: %d, string: %s!!",10,"ABCDEFG");
```
### Result in log:
```
    [INFO] 04.12.2015 16:47:27.676 [6152:6744] [loggertest.exe!main] Hello world! Ten: 10, string: ABCDEFG!!
```
### Code:
```
    LOG_WARNING("Testing warning at $(srcfile), line $(line)");
```
### Result in log:
```
    [WARNING] 04.12.2015 16:47:27.676 [6152:6744] [loggertest.exe!main] Testing warning at loggertest.cpp, line 185
```

### Code:
```
    char t[128];
    for (int i=0; i<128; i++) t[i] = i;
    LOG_BINARY_ERROR(t,sizeof(t));
```
### Result in log:
```
    [ERROR] 04.12.2015 16:47:35.519 [6152:6744] [loggertest.exe!main] 
    0000: 00 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F |................
    0010: 10 11 12 13 14 15 16 17 18 19 1A 1B 1C 1D 1E 1F |................
    0020: 20 21 22 23 24 25 26 27 28 29 2A 2B 2C 2D 2E 2F |.!"#$%&'()*+,-./
    0030: 30 31 32 33 34 35 36 37 38 39 3A 3B 3C 3D 3E 3F |0123456789:;<=>?
    0040: 40 41 42 43 44 45 46 47 48 49 4A 4B 4C 4D 4E 4F |@ABCDEFGHIJKLMNO
    0050: 50 51 52 53 54 55 56 57 58 59 5A 5B 5C 5D 5E 5F |PQRSTUVWXYZ[\]^_
    0060: 60 61 62 63 64 65 66 67 68 69 6A 6B 6C 6D 6E 6F |`abcdefghijklmno
    0070: 70 71 72 73 74 75 76 77 78 79 7A 7B 7C 7D 7E 7F |pqrstuvwxyz{|}~
``` 
### Code:
```
    LOG_MODULES_DEBUG;
```
### Result in log:
```
    [DEBUG] 04.12.2015 16:47:35.511 [6152:6744] [loggertest.exe!main]
    Base	Size	Module name	Image name	Version info
    ------------------------------------------------
    0x000000013F5E0000	360448	loggertest.exe	F:\WORK\logger\bin\Debug_x64\loggertest.exe	
    0x0000000076CD0000	1748992	ntdll.dll	C:\Windows\SYSTEM32\ntdll.dll	LangId:4B00409	FileVersion:"6.1.7600.16385 (win7_rtm.090713-1255)"	ProductVersion:"6.1.7600.16385"	CompanyName:"Microsoft Corporation"	FileDescription:"NT Layer DLL"	
    0x0000000076BB0000	1175552	kernel32.dll	C:\Windows\system32\kernel32.dll	LangId:4B00409	FileVersion:"6.1.7600.16385 (win7_rtm.090713-1255)"	ProductVersion:"6.1.7600.16385"	CompanyName:"Microsoft Corporation"	FileDescription:"Windows NT BASE API Client DLL"	
    ...
```
### Code:
```
    LOG_STACKTRACE_DEBUG;
```
### Result in log:
```
    [DEBUG] 04.12.2015 16:47:28.777 [6152:6744] [loggertest.exe!TestFunction] Stack trace:
    [2] <-- TestFunction +215 bytes [FUNCTION: TestFunction] [Line: f:\work\logger\samples\loggertest\loggertest.cpp(70) +0 bytes] [Mod:  loggertest, base: 000000013F5E0000] 
     Offset: 0x000000013F607427 Sym:  type: PDB, file: F:\WORK\logger\bin\Debug_x64\loggertest.exe
    [3] <-- Func +242 bytes [FUNCTION: Func] [Line: f:\work\logger\samples\loggertest\loggertest.cpp(80) +5 bytes] [Mod:  loggertest, base: 000000013F5E0000] 
     Offset: 0x000000013F607552 Sym:  type: PDB, file: F:\WORK\logger\bin\Debug_x64\loggertest.exe
    ...
```

## Source layout

```
include/log/
  logger.h, logger_c.h, logger_config.h ...   public headers
  logger_configure.h                          typed configuration
  core/                                       logger parts: config store and keys, header template,
                                              plugin registry, record dispatcher, owner election
  plugins/                                    built-in plugins
  platform/                                   all operating system specific code
    api.h                                     the contract the rest of the logger calls
    windows/ posix/ linux/ android/ apple/ unix/
src/logger_host, src/logger_dll               dll mode: loader and the logger library
tests/                                        unit, integration, multi-module and consumer tests
```

Only `include/log/platform/` tests `LOG_PLATFORM_*` macros; `scripts/check_platform_ifdefs.py`
checks this in CI.

## Building the tests

```sh
cmake -S . -B build -DCPPCROSSLOGGER_ENABLE_SAMPLES=OFF
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

The suite covers:
- single- and multi-threaded builds;
- executables with a linked and a loaded library, in each ownership scenario;
- the dll mode, with and without the library present.

`tests/consumer/` holds the projects CI uses to check `add_subdirectory`, `find_package` and the dll mode.
