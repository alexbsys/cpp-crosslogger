// Logger core parts tested on their own, without the global logger.
#include "../support/test_log_config.h"

#include <log/logger.h>
#include <log/core/config_store.h>
#include <log/core/header_template.h>
#include <log/core/plugin_registry.h>
#include <log/core/record_dispatcher.h>
#include <log/core/storage.h>

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {

using logging::detail::header_template;
using logging::detail::log_record;
using logging::detail::plugin_registry;
using logging::detail::record_context;
using logging::detail::record_dispatcher;

////////////////////////////////// helpers //////////////////////////////////

// Output that records what it gets; write() can be held to fill the queue.
class recording_output : public logging::logger_output_plugin_interface {
 public:
  explicit recording_output(std::vector<std::string>* texts, std::atomic<int>* alive = NULL)
      : texts_(texts), alive_(alive), held_(false) {
    if (alive_) ++*alive_;
  }
  ~recording_output() {
    if (alive_) --*alive_;
  }

  const char* type() const LOG_METHOD_OVERRIDE { return "recording"; }

  void write(int, const std::string&, const std::string& what) LOG_METHOD_OVERRIDE {
    std::unique_lock<std::mutex> lock(mutex_);
    released_.wait(lock, [this] { return !held_; });
    texts_->push_back(what);
  }

  void hold() {
    std::lock_guard<std::mutex> lock(mutex_);
    held_ = true;
  }
  void release() {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      held_ = false;
    }
    released_.notify_all();
  }

 private:
  std::vector<std::string>* texts_;
  std::atomic<int>* alive_;
  bool held_;
  std::mutex mutex_;
  std::condition_variable released_;
};

class named_plugin : public logging::logger_plugin_interface {
 public:
  explicit named_plugin(const char* name) : name_(name ? name : "") {}
  const char* type() const LOG_METHOD_OVERRIDE { return "named"; }
  const char* name() const LOG_METHOD_OVERRIDE { return name_.c_str(); }

 private:
  std::string name_;
};

class command_plugin : public logging::logger_command_plugin_interface {
 public:
  explicit command_plugin(int id) : id_(id) {}
  void get_cmd_ids(int* ids, int max) const LOG_METHOD_OVERRIDE {
    if (max > 0) ids[0] = id_;
  }

 private:
  int id_;
};

record_context sample_context() {
  record_context ctx;
  ctx.verb_level = logging::logger_verbose_warning;
  ctx.function_name = "fn";
  ctx.source_file = "file.cc";
  ctx.line_number = 42;
  ctx.module_path = "/opt/app/libthing.so";
  ctx.time.tm_year = 2024 - 1900;
  ctx.time.tm_mon = 2;
  ctx.time.tm_mday = 5;
  ctx.time.tm_hour = 7;
  ctx.time.tm_min = 8;
  ctx.time.tm_sec = 9;
  ctx.millisec = 12;
  ctx.process_id = 100;
  ctx.thread_id = 200;
  return ctx;
}

////////////////////////////// header_template //////////////////////////////

TEST(header_template, renders_every_token) {
  record_context ctx = sample_context();
  EXPECT_EQ("2024 24 03 3 05 5 07 7 08 8 09 9 012 12",
            header_template::render("$(yyyy) $(yy) $(MM) $(M) $(dd) $(d) $(hh) $(h) $(mm) $(m) $(ss) $(s) $(ttt) $(t)",
                                    ctx));
  EXPECT_EQ("100:200 WARNING 4", header_template::render("$(PID):$(TID) $(V) $(v)", ctx));
  EXPECT_EQ("file.cc:42 fn", header_template::render("$(srcfile):$(line) $(function)", ctx));
  EXPECT_EQ("libthing.so /opt/app/libthing.so", header_template::render("$(module) $(MODULE)", ctx));
}

TEST(header_template, missing_values_keep_the_token) {
  record_context ctx;
  EXPECT_EQ("$(srcfile) $(line) $(function) $(module) $(MODULE)",
            header_template::render("$(srcfile) $(line) $(function) $(module) $(MODULE)", ctx));
}

TEST(header_template, unknown_and_unterminated_tokens_are_literal) {
  record_context ctx = sample_context();
  EXPECT_EQ("$(nope) $(V", header_template::render("$(nope) $(V", ctx));
  EXPECT_EQ("a $ b $( c", header_template::render("a $ b $( c", ctx));
}

TEST(header_template, windows_module_path) {
  record_context ctx = sample_context();
  ctx.module_path = "C:\\app\\bin\\tool.exe";
  EXPECT_EQ("tool.exe", header_template::render("$(module)", ctx));
}

TEST(header_template, reports_module_use) {
  EXPECT_TRUE(header_template("[$(module)]").uses_module());
  EXPECT_TRUE(header_template("$(MODULE)").uses_module());
  EXPECT_FALSE(header_template("$(V) $(function)").uses_module());
  EXPECT_FALSE(header_template("").uses_module());
}

TEST(header_template, verbose_names) {
  EXPECT_STREQ("MUTE", logging::detail::verbose_name(logging::logger_verbose_mute));
  EXPECT_STREQ("FATAL", logging::detail::verbose_name(logging::logger_verbose_fatal));
  EXPECT_STREQ("ERROR", logging::detail::verbose_name(logging::logger_verbose_error));
  EXPECT_STREQ("INFO", logging::detail::verbose_name(logging::logger_verbose_info));
  EXPECT_STREQ("WARNING", logging::detail::verbose_name(logging::logger_verbose_warning));
  EXPECT_STREQ("DEBUG", logging::detail::verbose_name(logging::logger_verbose_debug));
}

//////////////////////////////// config_store ////////////////////////////////

TEST(config_store, requested_plugins_from_both_sources) {
  logging::cfg::KeyValueTypeList kv;
  logging::detail::cfg::set_value(kv, "logger::LoadPlugins", "a b:x  c");
  logging::detail::cfg::set_value(kv, "load:d", "1");
  logging::detail::cfg::set_value(kv, "load:e:y", "1");
  logging::detail::cfg::set_value(kv, "load:off", "0");

  std::vector<logging::detail::plugin_request> r = logging::detail::requested_plugins(kv);
  ASSERT_EQ(5u, r.size());
  EXPECT_EQ("a", r[0].first);
  EXPECT_EQ("", r[0].second);
  EXPECT_EQ("b", r[1].first);
  EXPECT_EQ("x", r[1].second);
  EXPECT_EQ("c", r[2].first);
  EXPECT_EQ("d", r[3].first);
  EXPECT_EQ("e", r[4].first);
  EXPECT_EQ("y", r[4].second);
}

TEST(config_store, settings_defaults_and_overrides) {
  logging::cfg::KeyValueTypeList kv;
  logging::detail::logger_settings s = logging::detail::logger_settings::decode(kv);
  EXPECT_EQ(logging::logger_verbose_all, s.verbose);
  EXPECT_EQ(logging::detail::kDefaultHeaderFormat, s.header_format);
  EXPECT_TRUE(s.log_sys_info);
  EXPECT_FALSE(s.process_macro_in_log_text);
  EXPECT_TRUE(s.load_plugins_from_config);

  logging::detail::cfg::set_value(kv, "logger::Verbose", "3");
  logging::detail::cfg::set_value(kv, "HdrFormat", "$(V)");
  logging::detail::cfg::set_value(kv, "logger::LogSysInfo", "0");
  s = logging::detail::logger_settings::decode(kv);
  EXPECT_EQ(3, s.verbose);
  EXPECT_EQ("$(V)", s.header_format);
  EXPECT_FALSE(s.log_sys_info);
}

/////////////////////////////////// storage ///////////////////////////////////

int g_freed = 0;
void count_free(logging::logger_interface*, const char*, logging::uint64_t, int64_t, void*) { ++g_freed; }

TEST(storage, set_replace_unset_clear) {
  g_freed = 0;
  int value = 0;
  {
    logging::detail::storage s(NULL);
    EXPECT_TRUE(s.set("a", 1, -1, &value, &count_free));
    void* pv = NULL;
    logging::uint64_t u = 0;
    int64_t i = 0;
    ASSERT_TRUE(s.read("a", &u, &i, &pv));
    EXPECT_EQ(1u, u);
    EXPECT_EQ(-1, i);
    EXPECT_EQ(&value, pv);

    EXPECT_FALSE(s.set("a", 2, 0, NULL, &count_free));  // replaced, old value freed
    EXPECT_EQ(1, g_freed);
    EXPECT_TRUE(s.unset("a"));
    EXPECT_EQ(2, g_freed);
    EXPECT_FALSE(s.unset("a"));

    s.set("b", 0, 0, NULL, &count_free);
    s.set("c", 0, 0, NULL, &count_free);
  }
  EXPECT_EQ(4, g_freed);  // the rest freed with the storage
}

/////////////////////////////// plugin_registry ///////////////////////////////

TEST(plugin_registry, same_plugin_attaches_once) {
  plugin_registry r(NULL);
  named_plugin* p = new named_plugin("one");
  EXPECT_TRUE(r.attach(p));
  EXPECT_FALSE(r.attach(p));  // still owned once, no double delete
  EXPECT_TRUE(r.is_attached("named", "one"));
  EXPECT_TRUE(r.detach(p));
  EXPECT_FALSE(r.is_attached("named", "one"));
}

TEST(plugin_registry, factory_plugins_go_with_the_factory) {
  plugin_registry r(NULL);
  logging::logger_plugin_default_factory<named_plugin> factory("named", logging::kLogPluginTypeBehavior);
  EXPECT_TRUE(r.register_factory(&factory));
  EXPECT_FALSE(r.register_factory(&factory));

  EXPECT_TRUE(r.create_and_attach("named", "a"));
  EXPECT_FALSE(r.create_and_attach("named", "a"));  // already attached
  EXPECT_TRUE(r.create_and_attach("named", "b"));
  EXPECT_FALSE(r.create_and_attach("missing", ""));

  std::vector<logging::logger_plugin_factory_interface*> factories;
  r.factories(factories);
  ASSERT_EQ(1u, factories.size());

  EXPECT_TRUE(r.unregister_factory(&factory));
  EXPECT_FALSE(r.is_attached("named", NULL));
  r.factories(factories);
  EXPECT_TRUE(factories.empty());
}

TEST(plugin_registry, factory_type_counts_as_attached) {
  plugin_registry r(NULL);
  // the factory type differs from the type() its plugins report
  logging::logger_plugin_default_factory<named_plugin> factory("alias", logging::kLogPluginTypeBehavior);
  r.register_factory(&factory);
  EXPECT_TRUE(r.create_and_attach("alias", "x"));
  EXPECT_TRUE(r.is_attached("alias", "x"));
  EXPECT_TRUE(r.is_attached("named", "x"));
  EXPECT_FALSE(r.create_and_attach("alias", "x"));
}

TEST(plugin_registry, commands_follow_attach_and_detach) {
  plugin_registry r(NULL);
  command_plugin* first = new command_plugin(0x7001);
  command_plugin* second = new command_plugin(0x7001);
  r.attach(first);
  r.attach(second);
  EXPECT_EQ(first, r.command(0x7001).get());
  EXPECT_FALSE(r.command(0x7002));

  r.detach(first);
  EXPECT_EQ(second, r.command(0x7001).get());
  r.detach(second);
  EXPECT_FALSE(r.command(0x7001));
}

TEST(plugin_registry, outputs_snapshot_updates) {
  plugin_registry r(NULL);
  std::vector<std::string> texts;
  EXPECT_EQ(0u, r.outputs()->size());
  recording_output* out = new recording_output(&texts);
  r.attach(out);
  EXPECT_EQ(1u, r.outputs()->size());
  r.detach(out);
  EXPECT_EQ(0u, r.outputs()->size());
}

TEST(plugin_registry, plugins_are_deleted_on_destruction) {
  std::atomic<int> alive(0);
  std::vector<std::string> texts;
  {
    plugin_registry r(NULL);
    r.attach(new recording_output(&texts, &alive));
    r.attach(new recording_output(&texts, &alive));
    EXPECT_EQ(2, alive);
  }
  EXPECT_EQ(0, alive);
}

////////////////////////////// record_dispatcher //////////////////////////////

record_dispatcher::options async_options(size_t max_queued, bool block) {
  record_dispatcher::options o;
  o.asynchronous = true;
  o.max_queued = max_queued;
  o.block_on_overflow = block;
  return o;
}

TEST(record_dispatcher, synchronous_writes_immediately) {
  plugin_registry r(NULL);
  std::vector<std::string> texts;
  r.attach(new recording_output(&texts));
  record_dispatcher d(r, record_dispatcher::options());
  d.write(log_record(logging::logger_verbose_info, "", "a"));
  ASSERT_EQ(1u, texts.size());
  EXPECT_EQ("a", texts[0]);
}

TEST(record_dispatcher, flush_waits_for_the_writer_thread) {
  plugin_registry r(NULL);
  std::vector<std::string> texts;
  recording_output* out = new recording_output(&texts);
  r.attach(out);
  record_dispatcher d(r, async_options(0, false));

  out->hold();
  for (int i = 0; i < 100; i++) d.write(log_record(logging::logger_verbose_info, "", std::to_string(i)));
  std::thread releaser([out] {
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    out->release();
  });
  d.flush(true);
  releaser.join();

  ASSERT_EQ(100u, texts.size());
  for (int i = 0; i < 100; i++) EXPECT_EQ(std::to_string(i), texts[i]);
}

TEST(record_dispatcher, stop_writes_the_queue) {
  plugin_registry r(NULL);
  std::vector<std::string> texts;
  r.attach(new recording_output(&texts));
  {
    record_dispatcher d(r, async_options(0, false));
    for (int i = 0; i < 50; i++) d.write(log_record(logging::logger_verbose_info, "", "x"));
    d.stop();
    EXPECT_EQ(50u, texts.size());
    d.write(log_record(logging::logger_verbose_info, "", "after stop"));  // synchronous now
    EXPECT_EQ("after stop", texts.back());
  }
}

TEST(record_dispatcher, overflow_drops_oldest_and_reports) {
  plugin_registry r(NULL);
  std::vector<std::string> texts;
  recording_output* out = new recording_output(&texts);
  r.attach(out);
  record_dispatcher d(r, async_options(10, false));

  out->hold();
  d.write(log_record(logging::logger_verbose_info, "", "taken"));
  std::this_thread::sleep_for(std::chrono::milliseconds(50));  // the writer thread blocks in write("taken")
  for (int i = 0; i < 30; i++) d.write(log_record(logging::logger_verbose_info, "", "x"));
  out->release();
  d.flush(true);

  bool reported = false;
  for (size_t i = 0; i < texts.size(); i++)
    if (texts[i].find("*** Log overflow. Removed") == 0) reported = true;
  EXPECT_TRUE(reported);
  EXPECT_LT(texts.size(), 31u);
}

TEST(record_dispatcher, overflow_blocks_callers_without_loss) {
  plugin_registry r(NULL);
  std::vector<std::string> texts;
  recording_output* out = new recording_output(&texts);
  r.attach(out);
  record_dispatcher d(r, async_options(5, true));

  out->hold();
  std::atomic<int> written(0);
  std::thread producer([&] {
    for (int i = 0; i < 40; i++) {
      d.write(log_record(logging::logger_verbose_info, "", "x"));
      ++written;
    }
  });
  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  EXPECT_LT(written.load(), 40);  // the producer is held by the full queue
  out->release();
  producer.join();
  d.flush(true);
  EXPECT_EQ(40u, texts.size());
}

TEST(record_dispatcher, after_queue_runs_after_queued_records) {
  plugin_registry r(NULL);
  std::vector<std::string> texts;
  recording_output* out = new recording_output(&texts);
  r.attach(out);
  record_dispatcher d(r, async_options(0, false));

  out->hold();
  for (int i = 0; i < 20; i++) d.write(log_record(logging::logger_verbose_info, "", "x"));
  std::atomic<int> seen(-1);
  d.after_queue([&] { seen = static_cast<int>(texts.size()); });  // does not wait for the held output
  EXPECT_EQ(-1, seen.load());
  out->release();
  d.flush(true);
  for (int i = 0; i < 100 && seen.load() < 0; i++) std::this_thread::sleep_for(std::chrono::milliseconds(10));
  EXPECT_EQ(20, seen.load());
}

TEST(record_dispatcher, after_queue_without_writer_thread_runs_at_once) {
  plugin_registry r(NULL);
  record_dispatcher d(r, record_dispatcher::options());
  bool ran = false;
  d.after_queue([&] { ran = true; });
  EXPECT_TRUE(ran);
}

TEST(record_dispatcher, stop_runs_pending_tasks) {
  plugin_registry r(NULL);
  std::vector<std::string> texts;
  recording_output* out = new recording_output(&texts);
  r.attach(out);
  record_dispatcher d(r, async_options(0, false));
  d.hold(std::chrono::seconds(10));
  d.write(log_record(logging::logger_verbose_info, "", "x"));
  bool ran = false;
  d.after_queue([&] { ran = true; });
  d.stop();
  EXPECT_TRUE(ran);
  EXPECT_EQ(1u, texts.size());
}

TEST(record_dispatcher, hold_keeps_records_queued_until_released) {
  plugin_registry r(NULL);
  std::vector<std::string> texts;
  r.attach(new recording_output(&texts));
  record_dispatcher d(r, async_options(0, false));

  d.hold(std::chrono::seconds(10));
  d.write(log_record(logging::logger_verbose_info, "", "a"));
  std::this_thread::sleep_for(std::chrono::milliseconds(50));
  EXPECT_EQ(0u, texts.size());
  d.release_hold();
  d.flush(true);
  ASSERT_EQ(1u, texts.size());
  EXPECT_EQ("a", texts[0]);
}

TEST(record_dispatcher, hold_ends_by_timeout) {
  plugin_registry r(NULL);
  std::vector<std::string> texts;
  r.attach(new recording_output(&texts));
  record_dispatcher d(r, async_options(0, false));

  d.hold(std::chrono::milliseconds(50));
  d.write(log_record(logging::logger_verbose_info, "", "a"));
  d.flush(true);  // returns once the hold expired and the record is written
  EXPECT_EQ(1u, texts.size());
}

}  // namespace
