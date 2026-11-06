// Configuration: key lookup order, plugin loading, INI files, config macros.
#include "../support/test_support.h"

#include <fstream>

using test::capture;

namespace {

class config_test : public test::logger_test {
 protected:
  std::string get_param(const char* key) {
    char buf[1024];
    buf[0] = 0;
    LOG_GET_LOGGER()->get_config_param(key, buf, sizeof(buf));
    return buf;
  }

  // Emits one record of every level and returns texts that passed memory_output:named.
  std::vector<std::string> named_output_texts() {
    capture::clear();
    LOG_DEBUG("d");
    LOG_INFO("i");
    LOG_WARNING("w");
    LOG_ERROR("e");
    LOG_FATAL("f");
    test::sync_logger();
    return capture::texts("named");
  }

  void TearDown() override {
    for (size_t i = 0; i < files_.size(); i++) test::remove_file(files_[i]);
    test::logger_test::TearDown();
  }

  std::string write_ini(const std::string& name, const std::string& content) {
    std::string path = test::current_dir() + "/" + name;
    std::ofstream out(path.c_str());
    out << content;
    files_.push_back(path);
    return path;
  }

  std::vector<std::string> files_;
};

TEST_F(config_test, get_config_param_returns_set_value) {
  LOG_SET_CONFIG_PARAM("custom::Key", "value 1");
  EXPECT_EQ("value 1", get_param("custom::Key"));
  EXPECT_EQ("", get_param("custom::Missing"));
}

TEST_F(config_test, get_config_param_macro) {
  LOG_SET_CONFIG_PARAM("custom::Key", "macro value");
  char buf[64] = {0};
  LOG_GET_CONFIG_PARAM("custom::Key", buf, sizeof(buf));
  EXPECT_STREQ("macro value", buf);
}

TEST_F(config_test, get_config_param_too_small_buffer) {
  LOG_SET_CONFIG_PARAM("custom::Key", "0123456789");
  char buf[4] = {'x', 'x', 'x', 'x'};
  EXPECT_EQ(0, LOG_GET_LOGGER()->get_config_param("custom::Key", buf, sizeof(buf)));
  EXPECT_EQ(0, buf[0]);
}

// Lookup order: type:name:key, type::key, logger::key, ::key, key
TEST_F(config_test, lookup_order_fully_qualified_wins) {
  LOG_SET_CONFIG_PARAM("logger::LoadPlugins", "builtin memory_output memory_output:named");
  LOG_SET_CONFIG_PARAM("Verbose", "255");
  LOG_SET_CONFIG_PARAM("::Verbose", "255");
  LOG_SET_CONFIG_PARAM("memory_output::Verbose", "255");
  LOG_SET_CONFIG_PARAM("memory_output:named:Verbose", std::to_string(LOGGER_VERBOSE_FATAL).c_str());

  std::vector<std::string> texts = named_output_texts();
  ASSERT_EQ(1u, texts.size());
  EXPECT_EQ("f", texts[0]);
}

TEST_F(config_test, lookup_order_type_section) {
  LOG_SET_CONFIG_PARAM("logger::LoadPlugins", "builtin memory_output memory_output:named");
  LOG_SET_CONFIG_PARAM("::Verbose", "255");
  LOG_SET_CONFIG_PARAM("memory_output::Verbose", std::to_string(LOGGER_VERBOSE_ERROR).c_str());

  std::vector<std::string> texts = named_output_texts();
  ASSERT_EQ(1u, texts.size());
  EXPECT_EQ("e", texts[0]);
}

TEST_F(config_test, lookup_order_logger_section_before_global) {
  LOG_SET_CONFIG_PARAM("logger::LoadPlugins", "builtin memory_output memory_output:named");
  LOG_SET_CONFIG_PARAM("::Verbose", "255");
  // logger::Verbose is also the logger-wide filter, keep it permissive for INFO
  LOG_SET_CONFIG_PARAM("logger::Verbose", std::to_string(LOGGER_VERBOSE_INFO | LOGGER_VERBOSE_FATAL).c_str());

  std::vector<std::string> texts = named_output_texts();
  ASSERT_EQ(2u, texts.size());
  EXPECT_EQ("i", texts[0]);
  EXPECT_EQ("f", texts[1]);
}

TEST_F(config_test, load_plugins_with_instance_names) {
  LOG_SET_CONFIG_PARAM("logger::LoadPlugins", "builtin memory_output:a memory_output:b");
  LOG_INFO("x");
  test::sync_logger();
  EXPECT_EQ(1u, capture::texts("a").size());
  EXPECT_EQ(1u, capture::texts("b").size());
}

TEST_F(config_test, load_section_creates_plugins) {
  LOG_SET_CONFIG_PARAM("load:memory_output:extra", "1");
  LOG_SET_CONFIG_PARAM("load:memory_output:disabled", "0");
  LOG_INFO("x");
  test::sync_logger();
  EXPECT_EQ(1u, capture::texts("extra").size());
  EXPECT_EQ(0u, capture::texts("disabled").size());
}

TEST_F(config_test, plugin_is_loaded_once) {
  LOG_SET_CONFIG_PARAM("logger::LoadPlugins", "builtin memory_output memory_output");
  LOG_RELOAD_CONFIG();
  LOG_INFO("x");
  test::sync_logger();
  EXPECT_EQ(1u, capture::texts().size());
}

TEST_F(config_test, unknown_plugin_is_ignored) {
  LOG_SET_CONFIG_PARAM("logger::LoadPlugins", "builtin no_such_plugin memory_output");
  LOG_INFO("x");
  test::sync_logger();
  EXPECT_EQ(1u, capture::texts().size());
}

TEST_F(config_test, config_macros_are_expanded) {
  LOG_SET_CONFIG_PARAM("logger::LoadPlugins", "builtin memory_output win_config_macro");
  LOG_SET_CONFIG_PARAM("custom::Dir", "$(CURRENTDIR)");
  EXPECT_EQ(test::current_dir(), get_param("custom::Dir"));

  LOG_SET_CONFIG_PARAM("custom::Exe", "$(EXEFILENAME)");
  EXPECT_EQ("logger_tests", get_param("custom::Exe").substr(0, 12));

  LOG_SET_CONFIG_PARAM("custom::ExeDir", "$(EXEDIR)");
  EXPECT_FALSE(get_param("custom::ExeDir").empty());
  EXPECT_NE(std::string::npos, get_param("custom::ExeDir").find_first_of("/\\"));

  LOG_SET_CONFIG_PARAM("custom::Temp", "$(TEMPPATH)");
  EXPECT_FALSE(get_param("custom::Temp").empty());

  // the test binary is the module that owns the logger
  LOG_SET_CONFIG_PARAM("custom::ModDir", "$(MODULEDIR)");
  EXPECT_EQ(get_param("custom::ExeDir"), get_param("custom::ModDir"));

  LOG_SET_CONFIG_PARAM("custom::ModFull", "$(MODULEFULLFILENAME)|$(EXEFULLFILENAME)");
  std::string full = get_param("custom::ModFull");
  EXPECT_EQ(full.substr(0, full.find('|')), full.substr(full.find('|') + 1));

  LOG_SET_CONFIG_PARAM("custom::ModName", "$(MODULEFILENAME)");
  EXPECT_EQ(get_param("custom::Exe"), get_param("custom::ModName"));
}

TEST_F(config_test, system_info_is_written_at_session_start) {
  LOG_SET_CONFIG_PARAM("logger::LogSysInfo", "1");
  LOG_INFO("first");
  test::sync_logger();

  std::vector<std::string> texts = capture::texts();
  ASSERT_EQ(2u, texts.size());
  const std::string& info = texts[0];
  const char* expected[] = {"SYSTEM INFORMATION", "Processor architecture: ", "Host Name: ", "Current user name: ",
                            "--- MEMORY ---", "Module Name: ", "logger_tests", "Temp dir: "};
  for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); i++)
    EXPECT_NE(std::string::npos, info.find(expected[i])) << expected[i] << "\n" << info;
  EXPECT_EQ("first", texts[1]);
}

TEST_F(config_test, ini_file_is_loaded) {
  std::string ini = write_ini("config_test_1.ini",
                              "; comment\n"
                              "[logger]\n"
                              "HdrFormat = <$(V)>\n"
                              "[memory_output:named]\n"
                              "Verbose = 1\n");

  LOG_SET_CONFIG_PARAM("ini_config::IniFilePaths", ("missing.ini;" + ini).c_str());
  LOG_SET_CONFIG_PARAM("logger::HdrFormat", NULL);
  LOG_SET_CONFIG_PARAM("logger::LoadPlugins", "builtin memory_output memory_output:named ini_config");
  LOG_RELOAD_CONFIG();

  EXPECT_EQ("1", get_param("memory_output:named:Verbose"));
  std::vector<std::string> named = named_output_texts();
  ASSERT_EQ(1u, named.size());
  EXPECT_EQ("f", named[0]);
}

TEST_F(config_test, code_overrides_ini) {
  std::string ini = write_ini("config_test_2.ini", "[logger]\nHdrFormat = <$(V)>\n");

  LOG_SET_CONFIG_PARAM("ini_config::IniFilePaths", ini.c_str());
  LOG_SET_CONFIG_PARAM("logger::LoadPlugins", "builtin memory_output ini_config");
  LOG_RELOAD_CONFIG();

  capture::clear();
  LOG_INFO("x");
  test::sync_logger();
  EXPECT_EQ("[INFO] x", capture::lines().back());
}

TEST_F(config_test, ini_load_section_creates_plugins) {
  std::string ini = write_ini("config_test_3.ini", "[load]\nmemory_output:fromini = 1\n");

  LOG_SET_CONFIG_PARAM("ini_config::IniFilePaths", ini.c_str());
  LOG_SET_CONFIG_PARAM("logger::LoadPlugins", "builtin memory_output ini_config");
  LOG_RELOAD_CONFIG();

  LOG_INFO("x");
  test::sync_logger();
  EXPECT_EQ(1u, capture::texts("fromini").size());
}

TEST_F(config_test, dump_state_lists_config_and_plugins) {
  LOG_SET_CONFIG_PARAM("custom::Key", "dumped");
  capture::clear();
  LOG_DUMP_STATE(LOGGER_VERBOSE_INFO);
  test::sync_logger();

  std::vector<std::string> texts = capture::texts();
  auto contains = [&](const std::string& what) {
    for (size_t i = 0; i < texts.size(); i++)
      if (texts[i].find(what) != std::string::npos) return true;
    return false;
  };
  EXPECT_TRUE(contains("custom::Key = dumped"));
  EXPECT_TRUE(contains("memory_output"));
}

TEST_F(config_test, version_is_reported) {
  EXPECT_NE(0u, LOG_GET_VERSION());
}

}  // namespace
