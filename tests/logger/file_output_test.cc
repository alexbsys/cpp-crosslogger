// File output plugin: content, filtering, rotation.
#include "../support/test_support.h"

namespace {

class file_output_test : public test::logger_test {
 protected:
  void SetUp() override {
    test::capture::clear();
    test::reset_logger("builtin win_config_macro file_output");
  }

  void TearDown() override {
    test::release_logger();
    for (size_t i = 0; i < files_.size(); i++) test::remove_file(files_[i]);
  }

  // Configures file_output to write to <current dir>/<name> and remembers the
  // file and its rotated copies for cleanup.
  std::string use_file(const std::string& name, const char* hdr = "[$(V)]") {
    std::string path = test::current_dir() + "/" + name;
    files_.push_back(path);
    for (int i = 1; i <= 5; i++) files_.push_back(path + "." + std::to_string(i));
    for (size_t i = 0; i < files_.size(); i++) test::remove_file(files_[i]);

    LOG_SET_CONFIG_PARAM("logger::HdrFormat", hdr);
    LOG_SET_CONFIG_PARAM("file_output::LogFileName", name.c_str());
    LOG_SET_CONFIG_PARAM("file_output::LogPath", "$(CURRENTDIR)");
    return path;
  }

  void log_all_levels() {
    LOG_DEBUG("TEST-DEBUG");
    LOG_INFO("TEST-INFO");
    LOG_WARNING("TEST-WARNING");
    LOG_ERROR("TEST-ERROR");
    LOG_FATAL("TEST-FATAL");
  }

  std::vector<std::string> files_;
};

TEST_F(file_output_test, verbose_nofilter) {
  std::string path = use_file("check_verbose_nofilter.log");
  LOG_SET_CONFIG_PARAM("file_output::FlushFileEveryWrite", "1");
  log_all_levels();
  test::release_logger();

  std::vector<std::string> lines = test::read_lines(path);
  ASSERT_EQ(5u, lines.size());
  EXPECT_EQ("[DEBUG] TEST-DEBUG", lines[0]);
  EXPECT_EQ("[INFO] TEST-INFO", lines[1]);
  EXPECT_EQ("[WARNING] TEST-WARNING", lines[2]);
  EXPECT_EQ("[ERROR] TEST-ERROR", lines[3]);
  EXPECT_EQ("[FATAL] TEST-FATAL", lines[4]);
}

TEST_F(file_output_test, verbose_filter_fatal_warning) {
  std::string path = use_file("check_verbose_filter_fatal_warning.log");
  std::string mask = std::to_string(LOGGER_VERBOSE_FATAL | LOGGER_VERBOSE_WARNING);
  LOG_SET_CONFIG_PARAM("logger::Verbose", mask.c_str());
  LOG_SET_CONFIG_PARAM("file_output::Verbose", mask.c_str());
  log_all_levels();
  test::release_logger();

  std::vector<std::string> lines = test::read_lines(path);
  ASSERT_EQ(2u, lines.size());
  EXPECT_EQ("[WARNING] TEST-WARNING", lines[0]);
  EXPECT_EQ("[FATAL] TEST-FATAL", lines[1]);
}

TEST_F(file_output_test, noheader_filter_nodebug) {
  std::string path = use_file("noheader_filter_nodebug.log", "");
  std::string mask = std::to_string(LOGGER_VERBOSE_NORMAL);
  LOG_SET_CONFIG_PARAM("logger::Verbose", mask.c_str());
  LOG_SET_CONFIG_PARAM("file_output::Verbose", mask.c_str());
  log_all_levels();
  test::release_logger();

  std::vector<std::string> lines = test::read_lines(path);
  ASSERT_EQ(4u, lines.size());
  EXPECT_EQ("TEST-INFO", lines[0]);
  EXPECT_EQ("TEST-WARNING", lines[1]);
  EXPECT_EQ("TEST-ERROR", lines[2]);
  EXPECT_EQ("TEST-FATAL", lines[3]);
}

TEST_F(file_output_test, session_starts_with_empty_line) {
  std::string path = use_file("session_start.log");
  LOG_INFO("x");
  test::release_logger();

  std::vector<std::string> lines = test::read_lines(path, false);
  ASSERT_EQ(2u, lines.size());
  EXPECT_EQ("", lines[0]);
  EXPECT_EQ("[INFO] x", lines[1]);
}

TEST_F(file_output_test, appends_between_sessions) {
  std::string path = use_file("append.log");
  LOG_INFO("first");
  test::release_logger();

  test::reset_logger("builtin win_config_macro file_output");
  LOG_SET_CONFIG_PARAM("logger::HdrFormat", "[$(V)]");
  LOG_SET_CONFIG_PARAM("file_output::LogFileName", "append.log");
  LOG_SET_CONFIG_PARAM("file_output::LogPath", "$(CURRENTDIR)");
  LOG_INFO("second");
  test::release_logger();

  std::vector<std::string> lines = test::read_lines(path);
  ASSERT_EQ(2u, lines.size());
  EXPECT_EQ("[INFO] first", lines[0]);
  EXPECT_EQ("[INFO] second", lines[1]);
}

TEST_F(file_output_test, flush_makes_content_visible) {
  std::string path = use_file("flush.log");
  LOG_INFO("visible");
  LOG_FLUSH();

  std::vector<std::string> lines = test::read_lines(path);
  ASSERT_EQ(1u, lines.size());
  EXPECT_EQ("[INFO] visible", lines[0]);
}

TEST_F(file_output_test, strong_header) {
  std::string path =
      use_file("check_strong_header.log", "$(V) $(dd) $(MM) $(yyyy) $(hh) $(mm) $(ss) $(ttt) $(PID) $(TID) $(function)");
  time_t now = time(NULL);
  struct tm timeinfo = *localtime(&now);
  LOG_INFO("TEST-INFO");
  test::release_logger();

  std::vector<std::string> lines = test::read_lines(path);
  ASSERT_EQ(1u, lines.size());

  char verbose[256];
  char function[256];
  function[0] = 0;
  int dd, MM, yyyy, hh, mm, ss, ttt, pid, tid;
  ASSERT_EQ(11, sscanf(lines[0].c_str(), "%255s %d %d %d %d %d %d %d %d %d %255s", verbose, &dd, &MM, &yyyy, &hh, &mm,
                       &ss, &ttt, &pid, &tid, function));

  EXPECT_STREQ("INFO", verbose);
  EXPECT_EQ(timeinfo.tm_mday, dd);
  EXPECT_EQ(timeinfo.tm_mon + 1, MM);
  EXPECT_EQ(timeinfo.tm_year + 1900, yyyy);
  EXPECT_EQ(static_cast<int>(test::current_pid()), pid);
  EXPECT_GT(strlen(function), 0u);
}

TEST_F(file_output_test, scroll_by_size) {
  const int max_file_size = 50;
  std::string path = use_file("noheader_scroll.log", "");
  LOG_SET_CONFIG_PARAM("file_output::ScrollFileSize", std::to_string(max_file_size).c_str());
  LOG_SET_CONFIG_PARAM("file_output::ScrollFileCount", "2");

  for (int i = 1; i <= 17; i++) LOG_FATAL("TEST-FATAL %3d 12345", i);  // 21 bytes per line
  test::release_logger();

  ASSERT_TRUE(test::file_exists(path));
  ASSERT_TRUE(test::file_exists(path + ".1"));
  ASSERT_TRUE(test::file_exists(path + ".2"));
  EXPECT_FALSE(test::file_exists(path + ".3"));

  EXPECT_LE(test::read_file(path).size(), static_cast<size_t>(max_file_size * 2));
  EXPECT_LE(test::read_file(path + ".1").size(), static_cast<size_t>(max_file_size * 2));
  EXPECT_LE(test::read_file(path + ".2").size(), static_cast<size_t>(max_file_size * 2));

  // newest records stay in the main file
  std::vector<std::string> lines = test::read_lines(path);
  ASSERT_FALSE(lines.empty());
  EXPECT_EQ("TEST-FATAL  17 12345", lines.back());
}

TEST_F(file_output_test, scroll_every_run) {
  std::string path = use_file("scroll_every_run.log", "");
  LOG_INFO("run1");
  test::release_logger();

  test::reset_logger("builtin win_config_macro file_output");
  LOG_SET_CONFIG_PARAM("logger::HdrFormat", "");
  LOG_SET_CONFIG_PARAM("file_output::ScrollFileEveryRun", "1");
  LOG_SET_CONFIG_PARAM("file_output::LogFileName", "scroll_every_run.log");
  LOG_SET_CONFIG_PARAM("file_output::LogPath", "$(CURRENTDIR)");
  LOG_INFO("run2");
  test::release_logger();

  std::vector<std::string> current = test::read_lines(path);
  std::vector<std::string> previous = test::read_lines(path + ".1");
  ASSERT_EQ(1u, current.size());
  ASSERT_EQ(1u, previous.size());
  EXPECT_EQ("run2", current[0]);
  EXPECT_EQ("run1", previous[0]);
}

TEST_F(file_output_test, creates_log_directory) {
  std::string dir = test::current_dir() + "/file_output_test_dir/nested";
  std::string path = dir + "/created.log";
  files_.push_back(path);
  LOG_SET_CONFIG_PARAM("file_output::LogFileName", "created.log");
  LOG_SET_CONFIG_PARAM("file_output::LogPath", dir.c_str());
  LOG_INFO("x");
  test::release_logger();

  EXPECT_TRUE(test::file_exists(path));
}

}  // namespace
