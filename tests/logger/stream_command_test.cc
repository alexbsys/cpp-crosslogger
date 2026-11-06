// Stream interface and command plugins (binary dump, exceptions, objmon, modules, stacktrace).
#include "../support/test_support.h"

#include <stdexcept>

using test::capture;

namespace {

class stream_command_test : public test::logger_test {
 protected:
  void SetUp() override {
    capture::clear();
    test::reset_logger("builtin memory_output binary_cmd exception_cmd objmon_cmd modules_cmd stacktrace_cmd");
  }
};

TEST_F(stream_command_test, stream_writes_one_record) {
  LOGS_INFO() << "value=" << 42 << ' ' << 1.5;
  test::sync_logger();

  std::vector<std::string> lines = capture::lines();
  ASSERT_EQ(1u, lines.size());
  EXPECT_EQ("[INFO] value=42 1.5", lines[0]);
}

TEST_F(stream_command_test, stream_levels) {
  LOGS_DEBUG() << "d";
  LOGS_WARNING() << "w";
  LOGS_ERROR() << "e";
  LOGS_FATAL() << "f";
  test::sync_logger();

  std::vector<std::string> lines = capture::lines();
  ASSERT_EQ(4u, lines.size());
  EXPECT_EQ("[DEBUG] d", lines[0]);
  EXPECT_EQ("[WARNING] w", lines[1]);
  EXPECT_EQ("[ERROR] e", lines[2]);
  EXPECT_EQ("[FATAL] f", lines[3]);
}

TEST_F(stream_command_test, stream_percent_is_literal) {
  LOGS_INFO() << "100% %s %d";
  test::sync_logger();
  EXPECT_EQ("100% %s %d", capture::texts().back());
}

TEST_F(stream_command_test, binary_dump) {
  const char data[] = "ABCDEFGHIJKLMNOPQR";
  LOG_BINARY_INFO(data, 18);
  test::sync_logger();

  std::vector<std::string> texts = capture::texts();
  ASSERT_EQ(1u, texts.size());
  EXPECT_EQ(
      "0000: 41 42 43 44 45 46 47 48 49 4A 4B 4C 4D 4E 4F 50 |ABCDEFGHIJKLMNOP\n"
      "0010: 51 52                                           |QR\n",
      texts[0]);
}

TEST_F(stream_command_test, binary_dump_replaces_non_printable) {
  const unsigned char data[] = {0x00, 0x20, 0x41};
  LOG_BINARY_DEBUG(data, 3);
  test::sync_logger();
  ASSERT_EQ(1u, capture::texts().size());
  EXPECT_NE(std::string::npos, capture::texts()[0].find("|..A")) << capture::texts()[0];
}

TEST_F(stream_command_test, unknown_command_is_ignored) {
  LOG_CMD(0x7777, LOGGER_VERBOSE_INFO, NULL, 0);
  test::sync_logger();
  EXPECT_TRUE(capture::texts().empty());
}

TEST_F(stream_command_test, exception_text_command) {
  LOG_EXCEPTION_TEXT_ERROR("boom");
  test::sync_logger();
  ASSERT_EQ(1u, capture::texts().size());
  EXPECT_EQ("*** Exception occured: boom\n", capture::texts()[0]);
}

TEST_F(stream_command_test, std_exception_command) {
  std::runtime_error e("bad thing");
  LOG_EXCEPTION_DEBUG(&e);
  test::sync_logger();
  ASSERT_EQ(1u, capture::texts().size());
  EXPECT_NE(std::string::npos, capture::texts()[0].find("bad thing")) << capture::texts()[0];
}

TEST_F(stream_command_test, modules_dump_lists_test_binary) {
  LOG_MODULES_INFO();
  test::sync_logger();
  ASSERT_EQ(1u, capture::texts().size());
  EXPECT_NE(std::string::npos, capture::texts()[0].find("logger_tests")) << capture::texts()[0];
}

TEST_F(stream_command_test, stacktrace_is_not_empty) {
  LOG_STACKTRACE_INFO();
  test::sync_logger();
  ASSERT_EQ(1u, capture::texts().size());
  EXPECT_FALSE(capture::texts()[0].empty());
}

class monitored_object {
 public:
  monitored_object() { LOG_OBJMON_REGISTER_INSTANCE(); }
  virtual ~monitored_object() { LOG_OBJMON_UNREGISTER_INSTANCE(); }
};

TEST_F(stream_command_test, objmon_counts_live_objects) {
  int before = -1;
  LOG_OBJMON_GET_REGISTERED_OBJECTS_COUNT(&before);
  EXPECT_EQ(0, before);

  {
    monitored_object a, b;
    int during = -1;
    LOG_OBJMON_GET_REGISTERED_OBJECTS_COUNT(&during);
    EXPECT_EQ(2, during);

    test::sync_logger();
    capture::clear();
    LOG_OBJMON_DUMP_INFO();
    test::sync_logger();
    ASSERT_EQ(1u, capture::texts().size());
    EXPECT_NE(std::string::npos, capture::texts()[0].find("monitored_object")) << capture::texts()[0];
  }

  int after = -1;
  LOG_OBJMON_GET_REGISTERED_OBJECTS_COUNT(&after);
  EXPECT_EQ(0, after);
}

}  // namespace
