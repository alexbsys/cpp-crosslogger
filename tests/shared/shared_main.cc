// Executable of the shared logger scenarios, the scenario is chosen at build time:
//   SCENARIO_FIRST_WINS - nobody claims ownership, lib_a's logger stays the shared one
//   SCENARIO_EXE_OWNER  - the executable is DEFINE_LOGGER_OWNER, it takes over from lib_a
//   SCENARIO_LIB_OWNER  - lib_b loaded at run time is the owner and takes over then
// Exit code 0 on success; failures are printed.
#include "shared_test.h"

#include <stdio.h>
#include <string.h>

#include <fstream>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#if SCENARIO_EXE_OWNER
DEFINE_LOGGER_OWNER_DEFAULT();
#else
DEFINE_LOGGER_DEFAULT();
#endif

namespace {

int failures = 0;

#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      printf("%s:%d: check failed: %s\n", __FILE__, __LINE__, #cond); \
      failures++;                                                      \
    }                                                                  \
  } while (0)

struct library {
  void* handle;
  module_logger_fn logger;
  module_logger_fn initial_logger;
  module_log_fn log;
};

void* find_symbol(void* handle, const char* name) {
#ifdef _WIN32
  return reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(handle), name));
#else
  return dlsym(handle, name);
#endif
}

bool load_lib_b(library& lib) {
  std::string dir = LIB_B_DIR;
#ifdef _WIN32
  lib.handle = LoadLibraryA((dir + "/" LIB_B_FILE).c_str());
#else
  lib.handle = dlopen((dir + "/" LIB_B_FILE).c_str(), RTLD_NOW | RTLD_LOCAL);
#endif
  if (!lib.handle) return false;
  lib.logger = reinterpret_cast<module_logger_fn>(find_symbol(lib.handle, "b_logger"));
  lib.initial_logger = reinterpret_cast<module_logger_fn>(find_symbol(lib.handle, "b_initial_logger"));
  lib.log = reinterpret_cast<module_log_fn>(find_symbol(lib.handle, "b_log"));
  return lib.logger && lib.initial_logger && lib.log;
}

std::vector<std::string> read_log() {
  std::string path = logging::detail::platform::current_directory() + "/" +
                     logging::detail::utils::get_process_file_name() + ".log";
  std::vector<std::string> lines;
  std::ifstream in(path.c_str());
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
    if (!line.empty()) lines.push_back(line);
  }
  return lines;
}

// "[<module file name>] text" where the module name contains module_part
bool line_is(const std::string& line, const char* module_part, const char* text) {
  size_t close = line.find("] ");
  if (line.empty() || line[0] != '[' || close == std::string::npos) return false;
  std::string module = line.substr(1, close - 1);
  return module.find(module_part) != std::string::npos && line.substr(close + 2) == text;
}

}  // namespace

int main() {
  logging::logger_interface* exe = logging::_logger->get();
  logging::logger_interface* a_first = a_initial_logger();
  CHECK(exe != NULL);
  CHECK(a_first != NULL);
  CHECK(logging::detail::find_shared_logger() == exe);
  CHECK(exe->is_master());
#if SCENARIO_EXE_OWNER
  CHECK(exe != a_first);
  CHECK(!a_first->is_master());
  CHECK(a_logger() == a_first);  // lib_a keeps its instance, it forwards to ours
#else
  CHECK(exe == a_first);
  CHECK(a_logger() == exe);
#endif

  LOG_INFO("exe main");
  a_log("a call");

  library b;
  CHECK(load_lib_b(b));
  if (!failures) {
#if SCENARIO_LIB_OWNER
    logging::logger_interface* owner = b.logger();
    CHECK(owner == b.initial_logger());
    CHECK(owner != exe);
    CHECK(owner->is_master());
    CHECK(!exe->is_master());
    CHECK(logging::detail::find_shared_logger() == owner);
    CHECK(logging::_logger->get() == exe);  // forwards to the owner
#else
    CHECK(b.logger() == exe);
    CHECK(b.initial_logger() == exe);
#endif
    b.log("b call");
  }

  LOG_SET_CONFIG_PARAM("test::Key", "exe value");
  char value[64] = {0};
  a_logger()->get_config_param("test::Key", value, sizeof(value));
  CHECK(strcmp(value, "exe value") == 0);

  LOG_INFO("exe end");
  LOG_FLUSH();

  std::vector<std::string> lines = read_log();
  const char* expected[][2] = {{"shared_lib_a", "lib_a init"}, {"shared_test_", "exe main"},  {"shared_lib_a", "a call"},
                               {"shared_lib_b", "lib_b init"}, {"shared_lib_b", "b call"}, {"shared_test_", "exe end"}};
  const size_t expected_count = sizeof(expected) / sizeof(expected[0]);
  CHECK(lines.size() == expected_count);
  for (size_t i = 0; i < lines.size() && i < expected_count; i++) {
    if (!line_is(lines[i], expected[i][0], expected[i][1])) {
      printf("line %d: '%s', expected '[*%s*] %s'\n", (int)i, lines[i].c_str(), expected[i][0], expected[i][1]);
      failures++;
    }
  }
  if (failures)
    for (size_t i = 0; i < lines.size(); i++) printf("log: %s\n", lines[i].c_str());

  printf("%s\n", failures ? "FAILED" : "PASSED");
  return failures ? 1 : 0;
}
