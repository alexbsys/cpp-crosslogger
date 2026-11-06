// Client of the logger DLL (LOG_USE_DLL): the logger lives in logger_dll and
// this executable reaches it through logger_load_dll.c.
//   DLL_EXPECT_LIBRARY=1 - the library is next to the executable
//   DLL_EXPECT_LIBRARY=0 - it is not found, every call must be a harmless no-op
// Exit code 0 on success; failures are printed.
#define LOG_ENABLED 1
#define LOG_USE_DLL 1
#include <log/logger.h>

#include <stdio.h>
#include <string.h>

#include <atomic>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

extern "C" int LOG_CDECL logger_is_dll_loaded();

namespace {

int failures = 0;

#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      printf("%s:%d: check failed: %s\n", __FILE__, __LINE__, #cond); \
      failures++;                                                      \
    }                                                                  \
  } while (0)

const int kThreads = 8;

std::string config_value(const char* key) {
  char buf[128] = "untouched";
  LOG_GET_CONFIG_PARAM(key, buf, sizeof(buf));
  return buf;
}

std::string key_of(int i) { return "test::k" + std::to_string(i); }

// The first calls come from several threads at once: none may be lost while
// the library loads.
void first_calls_from_threads() {
  std::atomic<bool> go(false);
  std::vector<std::thread> threads;
  for (int i = 0; i < kThreads; i++)
    threads.push_back(std::thread([&go, i] {
      while (!go) std::this_thread::yield();
      LOG_SET_CONFIG_PARAM(key_of(i).c_str(), std::to_string(i).c_str());
    }));
  go = true;
  for (size_t i = 0; i < threads.size(); i++) threads[i].join();
}

std::vector<std::string> read_lines(const std::string& path) {
  std::vector<std::string> lines;
  std::ifstream in(path.c_str());
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
    if (!line.empty()) lines.push_back(line);
  }
  return lines;
}

}  // namespace

int main(int argc, char** argv) {
  (void)argc;
  std::string log_file = std::string(argv[0]) + ".log";
  remove(log_file.c_str());

  first_calls_from_threads();

#if DLL_EXPECT_LIBRARY
  CHECK(logger_is_dll_loaded());
  CHECK(LOG_GET_VERSION() != 0);
  CHECK(LOG_GET_LOGGER() != NULL);
  for (int i = 0; i < kThreads; i++) CHECK(config_value(key_of(i).c_str()) == std::to_string(i));

  size_t slash = log_file.find_last_of("/\\");
  LOG_SET_CONFIG_PARAM("logger::LogSysInfo", "0");
  LOG_SET_CONFIG_PARAM("logger::HdrFormat", "");
  LOG_SET_CONFIG_PARAM("file_output::LogPath", slash == std::string::npos ? "." : log_file.substr(0, slash).c_str());
  LOG_SET_CONFIG_PARAM("file_output::LogFileName", log_file.substr(slash + 1).c_str());
  LOG_SET_CONFIG_PARAM("file_output::FlushFileEveryWrite", "1");
  LOG_SET_CONFIG_PARAM("logger::LoadPlugins", "builtin file_output");
  LOG_INFO("via dll %d", 1);
  LOG_FLUSH();
  std::vector<std::string> lines = read_lines(log_file);
  CHECK(lines.size() == 1 && lines[0] == "via dll 1");
#else
  CHECK(!logger_is_dll_loaded());
  CHECK(LOG_GET_VERSION() == 0);
  CHECK(LOG_GET_LOGGER() == NULL);
  CHECK(config_value("test::k0").empty());
  LOG_INFO("dropped %d", 1);
  LOG_FLUSH();
#endif

  LOG_SHUTDOWN();
  LOG_SHUTDOWN();  // twice is fine
  LOG_INFO("after shutdown %d", 2);
  LOG_SET_CONFIG_PARAM("test::after", "1");
  CHECK(config_value("test::after").empty());
  CHECK(LOG_GET_VERSION() == 0);
  CHECK(LOG_GET_LOGGER() == NULL);
  LOG_FLUSH();
#if DLL_EXPECT_LIBRARY
  CHECK(read_lines(log_file).size() == 1);
#endif

  remove(log_file.c_str());
  printf("%s\n", failures ? "FAILED" : "PASSED");
  return failures ? 1 : 0;
}
