// Crash handler plugin: a crashing child process writes the report to its log file.
#include "../support/test_support.h"

#include <thread>

#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
#define CRASH_TEST_UNDER_SANITIZER 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer)
#define CRASH_TEST_UNDER_SANITIZER 1
#endif
#endif

namespace {

const char* kCrashLog = "crash_test.log";

class crash_test : public test::logger_test {
 protected:
  void SetUp() override {
#ifdef CRASH_TEST_UNDER_SANITIZER
    GTEST_SKIP() << "sanitizers own the fault signals";
#endif
    test::logger_test::SetUp();
    GTEST_FLAG_SET(death_test_style, "threadsafe");
    test::remove_file(kCrashLog);
  }
  void TearDown() override {
    test::logger_test::TearDown();
    test::remove_file(kCrashLog);
  }
};

void crash_in_thread() {
  // a separate thread keeps the fault away from any exception guard of the test framework
  std::thread([] {
    volatile int* null_pointer = NULL;
    *null_pointer = 1;
  }).join();
}

void log_and_crash() {
  test::reset_logger("builtin file_output crashhandler_cmd modules_cmd objmon_cmd");
  LOG_SET_CONFIG_PARAM("file_output::LogPath", ".");
  LOG_SET_CONFIG_PARAM("file_output::LogFileName", kCrashLog);
  LOG_SET_CONFIG_PARAM("crash_dump::CreateDumpFile", "0");
  LOG_CMD(0x100A, 0, NULL, 0);
  LOG_INFO("before crash");
  crash_in_thread();
}

TEST_F(crash_test, crash_is_reported_and_process_dies) {
  EXPECT_DEATH(log_and_crash(), "");

  std::string log = test::read_file(kCrashLog);
  EXPECT_NE(std::string::npos, log.find("before crash")) << log;
#ifdef _WIN32
  EXPECT_NE(std::string::npos, log.find("Unhandled Exception")) << log;
  EXPECT_NE(std::string::npos, log.find("ACCESS VIOLATION")) << log;
#else
  EXPECT_NE(std::string::npos, log.find("Got signal 11 (SIGSEGV)")) << log;
#endif
  EXPECT_NE(std::string::npos, log.find("*** STACKTRACE ***")) << log;
  EXPECT_NE(std::string::npos, log.find("*** END STACKTRACE ***")) << log;
}

TEST_F(crash_test, uninstalled_handler_reports_nothing) {
  EXPECT_DEATH(
      {
        test::reset_logger("builtin file_output crashhandler_cmd");
        LOG_SET_CONFIG_PARAM("file_output::LogPath", ".");
        LOG_SET_CONFIG_PARAM("file_output::LogFileName", kCrashLog);
        LOG_CMD(0x100A, 0, NULL, 0);
        LOG_CMD(0x100B, 0, NULL, 0);
        LOG_INFO("before crash");
        LOG_FLUSH();
        crash_in_thread();
      },
      "");

  std::string log = test::read_file(kCrashLog);
  EXPECT_NE(std::string::npos, log.find("before crash")) << log;
  EXPECT_EQ(std::string::npos, log.find("STACKTRACE")) << log;
}

TEST_F(crash_test, release_removes_handler) {
  test::reset_logger("builtin memory_output crashhandler_cmd");
  LOG_CMD(0x100A, 0, NULL, 0);
  test::release_logger();

  // nothing must point into the released logger now
  EXPECT_DEATH(crash_in_thread(), "");
}

}  // namespace
