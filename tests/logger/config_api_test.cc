// Configuration conveniences: key aliases, readable values, the environment
// variable, value sources in LOG_DUMP_STATE and the typed builder.
#include "../support/test_support.h"

#include <log/logger_configure.h>

#include <stdlib.h>

#include <fstream>

using test::capture;

namespace {

void set_env(const char* name, const char* value) {
#if defined(_WIN32)
  _putenv_s(name, value ? value : "");
#else
  if (value)
    setenv(name, value, 1);
  else
    unsetenv(name);
#endif
}

class config_api_test : public test::logger_test {
 protected:
  void TearDown() override {
    set_env(LOG_CONFIG_ENV, NULL);
    test::logger_test::TearDown();
    for (size_t i = 0; i < files_.size(); i++) test::remove_file(files_[i]);
  }

  std::string get_param(const char* key) {
    char buf[1024];
    buf[0] = 0;
    LOG_GET_LOGGER()->get_config_param(key, buf, sizeof(buf));
    return buf;
  }

  std::string write_file(const std::string& name, const std::string& content) {
    std::string path = test::current_dir() + "/" + name;
    std::ofstream out(path.c_str());
    out << content;
    files_.push_back(path);
    return path;
  }

  std::vector<std::string> dump() {
    capture::clear();
    LOG_DUMP_STATE(LOGGER_VERBOSE_INFO);
    test::sync_logger();
    return capture::texts();
  }

  static bool contains(const std::vector<std::string>& lines, const std::string& what) {
    for (size_t i = 0; i < lines.size(); i++)
      if (lines[i].find(what) != std::string::npos) return true;
    return false;
  }

  std::vector<std::string> files_;
};

TEST_F(config_api_test, alias_from_code) {
  LOG_SET_CONFIG_PARAM("logger::level", "warning");
  EXPECT_EQ("7", get_param("logger::Verbose"));
  EXPECT_EQ("warning", get_param("logger::level"));

  capture::clear();
  LOG_INFO("i");
  LOG_WARNING("w");
  test::sync_logger();
  std::vector<std::string> texts = capture::texts();
  ASSERT_EQ(1u, texts.size());
  EXPECT_EQ("w", texts[0]);
}

TEST_F(config_api_test, readable_value_of_canonical_key) {
  LOG_SET_CONFIG_PARAM("logger::Verbose", "error");
  EXPECT_EQ("3", get_param("logger::Verbose"));
}

TEST_F(config_api_test, alias_from_ini) {
  std::string ini = write_file("config_api_test_1.ini",
                               "[memory_output:named]\n"
                               "level = fatal\n"
                               "[file_output]\n"
                               "max_size = 1K\n");
  LOG_SET_CONFIG_PARAM("ini_config::paths", ini.c_str());
  LOG_SET_CONFIG_PARAM("logger::plugins", "builtin memory_output memory_output:named ini");
  LOG_RELOAD_CONFIG();

  EXPECT_EQ(ini, get_param("ini_config::IniFilePaths"));
  EXPECT_EQ("1", get_param("memory_output:named:Verbose"));
  EXPECT_EQ("1024", get_param("file_output::ScrollFileSize"));

  capture::clear();
  LOG_ERROR("e");
  LOG_FATAL("f");
  test::sync_logger();
  std::vector<std::string> named = capture::texts("named");
  ASSERT_EQ(1u, named.size());
  EXPECT_EQ("f", named[0]);
}

TEST_F(config_api_test, environment_is_between_config_plugins_and_code) {
  std::string ini = write_file("config_api_test_2.ini", "[custom]\nA = ini\nB = ini\nC = ini\n");
  set_env(LOG_CONFIG_ENV, "custom::B=env; custom::C=env");

  LOG_SET_CONFIG_PARAM("custom::C", "code");
  LOG_SET_CONFIG_PARAM("ini_config::IniFilePaths", ini.c_str());
  LOG_SET_CONFIG_PARAM("logger::LoadPlugins", "builtin memory_output ini_config");
  LOG_RELOAD_CONFIG();

  EXPECT_EQ("ini", get_param("custom::A"));
  EXPECT_EQ("env", get_param("custom::B"));
  EXPECT_EQ("code", get_param("custom::C"));

  std::vector<std::string> lines = dump();
  EXPECT_TRUE(contains(lines, "custom::A = ini    [ini_config]"));
  EXPECT_TRUE(contains(lines, "custom::B = env    [env]"));
  EXPECT_TRUE(contains(lines, "custom::C = code    [code]"));
}

TEST_F(config_api_test, environment_aliases) {
  set_env(LOG_CONFIG_ENV, "level=error");
  LOG_RELOAD_CONFIG();
  EXPECT_EQ("error", get_param("level"));
  EXPECT_EQ("3", get_param("Verbose"));
}

TEST_F(config_api_test, dump_marks_unknown_keys) {
  LOG_SET_CONFIG_PARAM("logger::Verbos", "1");
  std::vector<std::string> lines = dump();
  EXPECT_TRUE(contains(lines, "logger::Verbos = 1    [code]    (unknown key)"));
  EXPECT_FALSE(contains(lines, "logger::HdrFormat = [$(V)]    [code]    (unknown key)"));
}

TEST_F(config_api_test, short_plugin_names) {
  LOG_SET_CONFIG_PARAM("logger::LoadPlugins", "builtin memory_output macros");
  std::vector<std::string> lines = dump();
  EXPECT_TRUE(contains(lines, "Plugin Name: win_config_macro"));
}

TEST_F(config_api_test, builder_sets_level_header_and_plugins) {
  logging::configure(logging::config().plugin("memory_output").level("error").header("<$(V)>"));

  capture::clear();
  LOG_WARNING("w");
  LOG_ERROR("e");
  test::sync_logger();
  std::vector<std::string> texts = capture::texts();
  ASSERT_EQ(1u, texts.size());
  EXPECT_EQ("e", texts[0]);
  EXPECT_EQ('<', capture::lines().back()[0]);
  EXPECT_EQ("builtin win_config_macro memory_output", get_param("logger::LoadPlugins"));
}

TEST_F(config_api_test, builder_file_output) {
  std::string dir = test::current_dir();
  std::string path = dir + "/config_api_builder.log";
  files_.push_back(path);

  logging::configure(logging::config().plugin("memory_output").file(dir, "config_api_builder.log").rotate(1 << 20, 2));
  EXPECT_EQ(dir, get_param("file_output::LogPath"));
  EXPECT_EQ("1048576", get_param("file_output::ScrollFileSize"));
  EXPECT_EQ("2", get_param("file_output::ScrollFileCount"));

  LOG_INFO("to the file");
  test::sync_logger();
  test::release_logger();

  std::string content = test::read_file(path);
  EXPECT_NE(std::string::npos, content.find("to the file")) << content;
}

TEST_F(config_api_test, presets) {
  logging::config::values_type tests = logging::config::tests().values();
  EXPECT_EQ(tests.back(), std::make_pair(std::string("logger::LoadPlugins"),
                                         std::string("builtin win_config_macro console_output")));
  bool debug = false;
  for (size_t i = 0; i < tests.size(); i++)
    if (tests[i].first == "logger::Verbose" && tests[i].second == "31") debug = true;
  EXPECT_TRUE(debug);

  logging::config::values_type desktop = logging::config::desktop().values();
  EXPECT_NE(std::string::npos, desktop.back().second.find("file_output"));
  EXPECT_NE(std::string::npos, desktop.back().second.find("crashhandler_cmd"));

  logging::config::values_type off = logging::config::desktop().console(false).crash_handler(false).values();
  EXPECT_EQ(std::string::npos, off.back().second.find("console_output"));
  EXPECT_EQ(std::string::npos, off.back().second.find("crashhandler_cmd"));
}

}  // namespace
