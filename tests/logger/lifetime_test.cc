// Logger lifetime: LOG_SHUTDOWN is final, nothing is left behind, calls after it are harmless.
#include "../support/test_support.h"
#include "../support/alloc_counter.h"

#include <atomic>
#include <thread>

using test::capture;

namespace {

class lifetime_test : public test::logger_test {};

std::atomic<int> g_alive(0);

class counted_output : public test::memory_output_plugin {
 public:
  explicit counted_output(const char* name) : test::memory_output_plugin(name) { ++g_alive; }
  ~counted_output() { --g_alive; }
};

TEST_F(lifetime_test, calls_after_shutdown_are_ignored) {
  LOG_INFO("before");
  test::sync_logger();
  EXPECT_EQ(1u, capture::texts().size());

  LOG_SHUTDOWN();
  capture::clear();

  LOG_INFO("after %d", 1);
  LOG_FATAL("after");
  LOG_CMD(0x1001, LOGGER_VERBOSE_INFO, "abc", 3);
  LOGS_INFO() << "stream after";
  LOG_SET_CONFIG_PARAM("logger::Verbose", "1");
  LOG_RELOAD_CONFIG();
  LOG_DUMP_STATE(LOGGER_VERBOSE_INFO);
  LOG_FLUSH();

  char buf[16] = "x";
  EXPECT_EQ(0, LOG_GET_CONFIG_PARAM("logger::Verbose", buf, sizeof(buf)));
  EXPECT_STREQ("", buf);
  EXPECT_FALSE(LOG_GET_LOGGER()->is_master());
  EXPECT_TRUE(capture::all().empty());
}

TEST_F(lifetime_test, shutdown_is_final) {
  LOG_SHUTDOWN();
  logging::logger_interface* dummy = LOG_GET_LOGGER();
  LOG_INFO("x");
  EXPECT_EQ(dummy, LOG_GET_LOGGER());  // no new logger is created
  LOG_SHUTDOWN();                       // twice is fine
  EXPECT_EQ(dummy, LOG_GET_LOGGER());
}

TEST_F(lifetime_test, plugin_attached_after_shutdown_is_deleted) {
  LOG_SHUTDOWN();
  g_alive = 0;
  EXPECT_FALSE(LOG_ATTACH_PLUGIN(new counted_output("late")));
  EXPECT_EQ(0, g_alive.load());
}

TEST_F(lifetime_test, shutdown_deletes_plugins) {
  g_alive = 0;
  ASSERT_TRUE(LOG_ATTACH_PLUGIN(new counted_output("a")));
  ASSERT_TRUE(LOG_ATTACH_PLUGIN(new counted_output("b")));
  EXPECT_EQ(2, g_alive.load());
  LOG_SHUTDOWN();
  EXPECT_EQ(0, g_alive.load());
}

TEST_F(lifetime_test, shutdown_writes_pending_records) {
  for (int i = 0; i < 200; i++) LOG_INFO("record %d", i);
  LOG_SHUTDOWN();
  EXPECT_EQ(200u, capture::texts().size());
}

TEST_F(lifetime_test, reset_starts_a_new_logger) {
  LOG_SHUTDOWN();
  test::reset_logger();
  LOG_INFO("again");
  test::sync_logger();
  ASSERT_EQ(1u, capture::texts().size());
  EXPECT_EQ("again", capture::texts()[0]);
}

void full_cycle() {
  test::reset_logger("builtin memory_output binary_cmd exception_cmd objmon_cmd modules_cmd stacktrace_cmd");
  LOG_INFO("text %d", 1);
  LOG_BINARY_INFO("abc", 3);
  LOG_MODULES_INFO();
  LOG_STACKTRACE_INFO();
  LOGS_WARNING() << "stream";
  LOG_GET_LOGGER()->set_storage_item("lifetime::item", 0, 0, NULL, NULL);
  LOG_SHUTDOWN();
  capture::clear();
}

TEST_F(lifetime_test, shutdown_frees_all_memory) {
  full_cycle();  // one-time statics of the runtime and the platform layer
  long long before = test::live_heap_bytes();
  for (int i = 0; i < 3; i++) full_cycle();
  EXPECT_EQ(before, test::live_heap_bytes());
}

TEST_F(lifetime_test, concurrent_first_use_creates_one_logger) {
  test::release_logger();  // back to "nothing created yet"
  logging::logger_interface* seen[8] = {};
  std::thread threads[8];
  for (int i = 0; i < 8; i++) threads[i] = std::thread([&seen, i] { seen[i] = LOG_GET_LOGGER(); });
  for (int i = 0; i < 8; i++) threads[i].join();
  for (int i = 1; i < 8; i++) EXPECT_EQ(seen[0], seen[i]);
}

}  // namespace
