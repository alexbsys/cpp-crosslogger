// Concurrent logging. Runs in both single- and multi-threaded builds.
#include "../support/test_support.h"

#include <atomic>
#include <map>
#include <thread>

using test::capture;

namespace {

class threading_test : public test::logger_test {};

TEST_F(threading_test, all_messages_from_all_threads_arrive_in_order) {
  const int kThreads = 8;
  static const int kPerThread = 300;
  LOG_SET_CONFIG_PARAM("logger::HdrFormat", "");

  std::vector<std::thread> threads;
  for (int t = 0; t < kThreads; t++) {
    threads.push_back(std::thread([t] {
      for (int i = 0; i < kPerThread; i++) LOG_INFO("%d %d", t, i);
    }));
  }
  for (size_t i = 0; i < threads.size(); i++) threads[i].join();
  test::sync_logger();

  std::vector<std::string> texts = capture::texts();
  std::map<int, int> next;
  int overflow_notices = 0;
  for (size_t i = 0; i < texts.size(); i++) {
    int t = -1, n = -1;
    if (sscanf(texts[i].c_str(), "%d %d", &t, &n) != 2) {
      overflow_notices++;
      continue;
    }
    EXPECT_EQ(next[t], n) << "thread " << t;
    next[t] = n + 1;
  }
  EXPECT_EQ(0, overflow_notices);
  for (int t = 0; t < kThreads; t++) EXPECT_EQ(kPerThread, next[t]);
}

TEST_F(threading_test, config_changes_while_logging) {
  std::atomic<bool> stop(false);
  std::atomic<int> written(0);
  std::thread writer([&stop, &written] {
    while (!stop) {
      LOG_INFO("spin");
      written++;
    }
  });
  for (int i = 0; i < 50 || written < 100; i++) {
    LOG_SET_CONFIG_PARAM("logger::HdrFormat", i % 2 ? "[$(V)]" : "$(TID)");
    if (i > 50) std::this_thread::yield();
  }
  stop = true;
  writer.join();
  test::sync_logger();
  EXPECT_FALSE(capture::texts().empty());
}

TEST_F(threading_test, flush_waits_for_pending_records) {
  LOG_SET_CONFIG_PARAM("logger::HdrFormat", "");
  for (int i = 0; i < 2000; i++) LOG_INFO("r%d", i);
  test::sync_logger();
  std::vector<std::string> texts = capture::texts();
  ASSERT_EQ(2000u, texts.size());
  EXPECT_EQ("r1999", texts.back());
}

TEST_F(threading_test, release_flushes_pending_records) {
  LOG_SET_CONFIG_PARAM("logger::HdrFormat", "");
  for (int i = 0; i < 500; i++) LOG_INFO("r%d", i);
  test::release_logger();
  EXPECT_EQ(500u, capture::texts().size());
}

}  // namespace
