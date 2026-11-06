// Plugin management and the shared key/value storage.
#include "../support/test_support.h"

#include <log/api/logger_user_plugin.h>

using test::capture;

namespace {

class plugin_storage_test : public test::logger_test {};

TEST_F(plugin_storage_test, attach_and_detach_plugin) {
  test::memory_output_plugin* plugin = new test::memory_output_plugin("manual");
  ASSERT_TRUE(LOG_ATTACH_PLUGIN(plugin));
  LOG_INFO("one");
  test::sync_logger();
  EXPECT_EQ(1u, capture::texts("manual").size());

  ASSERT_TRUE(LOG_DETACH_PLUGIN(plugin));  // the logger deletes the plugin
  LOG_INFO("two");
  test::sync_logger();
  EXPECT_EQ(1u, capture::texts("manual").size());
  EXPECT_EQ(2u, capture::texts().size());
}

TEST_F(plugin_storage_test, attach_same_plugin_twice_fails) {
  test::memory_output_plugin* plugin = new test::memory_output_plugin("twice");
  ASSERT_TRUE(LOG_ATTACH_PLUGIN(plugin));
  EXPECT_FALSE(LOG_ATTACH_PLUGIN(plugin));
}

TEST_F(plugin_storage_test, registered_factories_are_listed) {
  std::vector<logging::logger_plugin_factory_interface*> factories;
  LOG_GET_LOGGER()->get_registered_plugin_factories(factories);

  bool has_memory = false, has_file = false;
  for (size_t i = 0; i < factories.size(); i++) {
    if (std::string(factories[i]->type()) == "memory_output") has_memory = true;
    if (std::string(factories[i]->type()) == "file_output") has_file = true;
  }
  EXPECT_TRUE(has_memory);
  EXPECT_TRUE(has_file);
}

TEST_F(plugin_storage_test, unregister_factory) {
  test::memory_output_plugin_factory factory;
  ASSERT_TRUE(LOG_REGISTER_PLUGIN_FACTORY(&factory));
  EXPECT_TRUE(LOG_UNREGISTER_PLUGIN_FACTORY(&factory));
  EXPECT_FALSE(LOG_UNREGISTER_PLUGIN_FACTORY(&factory));

  std::vector<logging::logger_plugin_factory_interface*> factories;
  LOG_GET_LOGGER()->get_registered_plugin_factories(factories);
  for (size_t i = 0; i < factories.size(); i++) EXPECT_NE(&factory, factories[i]);
}

TEST_F(plugin_storage_test, unregister_factory_detaches_its_plugins) {
  logging::logger_plugin_default_factory<test::memory_output_plugin> factory("memory_extra",
                                                                             logging::kLogPluginTypeOutput);
  ASSERT_TRUE(LOG_REGISTER_PLUGIN_FACTORY(&factory));
  LOG_SET_CONFIG_PARAM("load:memory_extra:extra", "1");
  LOG_INFO("one");
  test::sync_logger();
  EXPECT_EQ(1u, capture::texts("extra").size());

  ASSERT_TRUE(LOG_UNREGISTER_PLUGIN_FACTORY(&factory));
  LOG_INFO("two");
  test::sync_logger();
  EXPECT_EQ(1u, capture::texts("extra").size());
}

TEST_F(plugin_storage_test, attached_plugin_gets_current_config) {
  LOG_SET_CONFIG_PARAM("memory_output:late:Verbose", "1");
  ASSERT_TRUE(LOG_ATTACH_PLUGIN(new test::memory_output_plugin("late")));
  LOG_INFO("info");
  LOG_FATAL("fatal");
  test::sync_logger();
  ASSERT_EQ(1u, capture::texts("late").size());
  EXPECT_EQ("fatal", capture::texts("late")[0]);
}

class echo_command_plugin : public logging::logger_command_plugin_interface {
 public:
  void get_cmd_ids(int* ids, int max) const LOG_METHOD_OVERRIDE {
    if (max > 0) ids[0] = 0x6001;
  }
  bool cmd(std::string& out, int, int, void*, const void* vparam, int iparam) LOG_METHOD_OVERRIDE {
    out = std::string("echo ") + static_cast<const char*>(vparam) + " " + std::to_string(iparam);
    return true;
  }
};

class sum_args_command_plugin : public logging::logger_args_command_plugin_interface {
 public:
  void get_cmd_ids(int* ids, int max) const LOG_METHOD_OVERRIDE {
    if (max > 0) ids[0] = 0x6002;
  }
  bool cmd_args(std::string& out, int, int, void*, const void*, int iparam, va_list args) LOG_METHOD_OVERRIDE {
    int sum = 0;
    for (int i = 0; i < iparam; i++) sum += va_arg(args, int);
    out = "sum " + std::to_string(sum);
    return true;
  }
};

TEST_F(plugin_storage_test, attached_command_plugin_serves_commands) {
  echo_command_plugin* plugin = new echo_command_plugin();
  ASSERT_TRUE(LOG_ATTACH_PLUGIN(plugin));
  LOG_CMD(0x6001, LOGGER_VERBOSE_INFO, "hi", 3);
  test::sync_logger();
  ASSERT_EQ(1u, capture::texts().size());
  EXPECT_EQ("echo hi 3", capture::texts()[0]);

  ASSERT_TRUE(LOG_DETACH_PLUGIN(plugin));
  LOG_CMD(0x6001, LOGGER_VERBOSE_INFO, "hi", 3);
  test::sync_logger();
  EXPECT_EQ(1u, capture::texts().size());
}

TEST_F(plugin_storage_test, command_with_variable_arguments) {
  ASSERT_TRUE(LOG_ATTACH_PLUGIN(new sum_args_command_plugin()));
  LOG_GET_LOGGER()->log_cmd_vargs(0x6002, LOGGER_VERBOSE_INFO, NULL, __FUNCTION__, __FILE__, __LINE__, NULL, 3, 1,
                                  2, 39);
  test::sync_logger();
  ASSERT_EQ(1u, capture::texts().size());
  EXPECT_EQ("sum 42", capture::texts()[0]);
}

TEST_F(plugin_storage_test, command_runs_but_filtered_result_is_not_written) {
  LOG_SET_CONFIG_PARAM("logger::Verbose", "1");
  echo_command_plugin* plugin = new echo_command_plugin();
  ASSERT_TRUE(LOG_ATTACH_PLUGIN(plugin));
  LOG_CMD(0x6001, LOGGER_VERBOSE_INFO, "hidden", 0);
  LOG_CMD(0x6001, LOGGER_VERBOSE_FATAL, "shown", 0);
  test::sync_logger();
  ASSERT_EQ(1u, capture::texts().size());
  EXPECT_EQ("echo shown 0", capture::texts()[0]);
}

TEST_F(plugin_storage_test, builtin_includes_exception_plugin) {
  LOG_SET_CONFIG_PARAM("logger::LoadPlugins", "builtin memory_output exception_cmd");
  LOG_EXCEPTION_TEXT_INFO("x");
  test::sync_logger();
  EXPECT_EQ(1u, capture::texts().size());
}

// --- user command plugin (C callbacks) ---

int g_user_plugin_live = 0;

void* user_create() {
  g_user_plugin_live++;
  return &g_user_plugin_live;
}

void user_destroy(void*) { g_user_plugin_live--; }

char* user_cmd(void*, int cmd_id, int, void*, const void* vparam, int iparam) {
  std::string s = "cmd " + std::to_string(cmd_id) + " " + static_cast<const char*>(vparam) + " " +
                  std::to_string(iparam);
  char* buf = static_cast<char*>(malloc(s.size() + 1));
  memcpy(buf, s.c_str(), s.size() + 1);
  return buf;
}

void user_free(void*, char* buf) { free(buf); }

TEST_F(plugin_storage_test, user_command_plugin) {
  logger_user_command_plugin_callbacks_type callbacks;
  memset(&callbacks, 0, sizeof(callbacks));
  callbacks.plugin_create_callback = &user_create;
  callbacks.plugin_destroy_callback = &user_destroy;
  callbacks.plugin_cmd_callback = &user_cmd;
  callbacks.plugin_free_buffer_callback = &user_free;

  int ids[] = {0x5001};
  logging::logger_user_command_plugin_factory factory("user_cmd", ids, 1, &callbacks);
  // the factory copies the callbacks
  ASSERT_TRUE(LOG_REGISTER_PLUGIN_FACTORY(&factory));
  LOG_SET_CONFIG_PARAM("logger::LoadPlugins", "builtin memory_output user_cmd");

  LOG_CMD(0x5001, LOGGER_VERBOSE_INFO, "arg", 7);
  test::sync_logger();
  ASSERT_EQ(1u, capture::texts().size());
  EXPECT_EQ("cmd 20481 arg 7", capture::texts()[0]);

  test::release_logger();
  EXPECT_EQ(0, g_user_plugin_live);
}

// --- storage ---

int g_freed = 0;
void count_free(logging::logger_interface*, const char*, logging::uint64_t, int64_t, void*) { g_freed++; }

TEST_F(plugin_storage_test, storage_set_read_unset) {
  logging::logger_interface* log = LOG_GET_LOGGER();
  int marker = 0;
  g_freed = 0;

  EXPECT_TRUE(log->set_storage_item("test::item", 1, -2, &marker, &count_free));

  logging::uint64_t u = 0;
  int64_t i = 0;
  void* pv = NULL;
  ASSERT_TRUE(log->read_storage_item("test::item", &u, &i, &pv));
  EXPECT_EQ(1u, u);
  EXPECT_EQ(-2, i);
  EXPECT_EQ(&marker, pv);

  // overwrite frees the previous value
  EXPECT_FALSE(log->set_storage_item("test::item", 3, 4, NULL, &count_free));
  EXPECT_EQ(1, g_freed);
  ASSERT_TRUE(log->read_storage_item("test::item", &u, &i, &pv));
  EXPECT_EQ(3u, u);
  EXPECT_EQ(NULL, pv);

  EXPECT_TRUE(log->unset_storage_item("test::item"));
  EXPECT_EQ(2, g_freed);
  EXPECT_FALSE(log->read_storage_item("test::item", &u, &i, &pv));
  EXPECT_FALSE(log->unset_storage_item("test::item"));
}

TEST_F(plugin_storage_test, storage_is_freed_with_logger) {
  g_freed = 0;
  LOG_GET_LOGGER()->set_storage_item("test::freed", 0, 0, NULL, &count_free);
  test::release_logger();
  EXPECT_EQ(1, g_freed);
}

TEST_F(plugin_storage_test, ref_counting) {
  logging::logger_interface* log = LOG_GET_LOGGER();
  int base = log->ref_counter();
  EXPECT_EQ(base + 1, log->ref());
  EXPECT_EQ(base, log->deref());
}

TEST_F(plugin_storage_test, is_master_without_sharing) { EXPECT_TRUE(LOG_GET_LOGGER()->is_master()); }

}  // namespace
