// Known configuration keys, aliases and readable values.
#include <log/core/config_keys.h>
#include <log/detail/logger_cfgfn.h>

#include <gtest/gtest.h>

using namespace logging::detail;

namespace {

std::string canonical_key(const std::string& key, const std::string& value = "1") {
  std::string k, v;
  canonical_config_entry(key, value, k, v);
  return k;
}

std::string canonical_value(const std::string& key, const std::string& value) {
  std::string k, v;
  canonical_config_entry(key, value, k, v);
  return v;
}

TEST(config_keys, aliases_map_to_canonical_names) {
  EXPECT_EQ("logger::Verbose", canonical_key("logger::level"));
  EXPECT_EQ("Verbose", canonical_key("level"));
  EXPECT_EQ("::Verbose", canonical_key("::level"));
  EXPECT_EQ("logger::HdrFormat", canonical_key("logger::HeaderFormat"));
  EXPECT_EQ("logger::HdrFormat", canonical_key("logger::header"));
  EXPECT_EQ("logger::LoadPlugins", canonical_key("logger::plugins"));
  EXPECT_EQ("file_output::LogPath", canonical_key("file_output::path"));
  EXPECT_EQ("file_output:second:ScrollFileSize", canonical_key("file_output:second:max_size"));
  EXPECT_EQ("ini_config::IniFilePaths", canonical_key("ini_config::paths"));
}

TEST(config_keys, level_alias_works_for_any_output) {
  EXPECT_EQ("memory_output:named:Verbose", canonical_key("memory_output:named:level"));
}

TEST(config_keys, aliases_of_other_sections_are_not_applied) {
  EXPECT_EQ("logger::path", canonical_key("logger::path"));
  EXPECT_EQ("custom::max_size", canonical_key("custom::max_size"));
  EXPECT_EQ("name", canonical_key("name"));
}

TEST(config_keys, canonical_entries_are_unchanged) {
  std::string k, v;
  EXPECT_FALSE(canonical_config_entry("logger::Verbose", "31", k, v));
  EXPECT_FALSE(canonical_config_entry("custom::Key", "debug", k, v));
  EXPECT_EQ("custom::Key", k);
  EXPECT_EQ("debug", v);
}

TEST(config_keys, verbose_names) {
  EXPECT_EQ("1", canonical_value("level", "fatal"));
  EXPECT_EQ("3", canonical_value("level", "error"));
  EXPECT_EQ("7", canonical_value("level", "warning"));
  EXPECT_EQ("15", canonical_value("level", "info"));
  EXPECT_EQ("31", canonical_value("level", "debug"));
  EXPECT_EQ("31", canonical_value("level", "ALL"));
  EXPECT_EQ("0", canonical_value("level", "off"));
  EXPECT_EQ("31", canonical_value("logger::Verbose", "fatal|debug"));  // names are thresholds
  EXPECT_EQ("7", canonical_value("logger::Verbose", "fatal, warning"));
  EXPECT_EQ("13", canonical_value("Verbose", "13"));
  EXPECT_EQ("bogus", canonical_value("level", "bogus"));
}

TEST(config_keys, sizes) {
  EXPECT_EQ("1024", canonical_value("file_output::max_size", "1K"));
  EXPECT_EQ("10485760", canonical_value("file_output::ScrollFileSize", "10M"));
  EXPECT_EQ("10485760", canonical_value("file_output::ScrollFileSize", "10 mb"));
  EXPECT_EQ("2147483647", canonical_value("file_output::ScrollFileSize", "8G"));
  EXPECT_EQ("4096", canonical_value("file_output::ScrollFileSize", "4096"));
  EXPECT_EQ("lots", canonical_value("file_output::ScrollFileSize", "lots"));
}

TEST(config_keys, known_keys) {
  EXPECT_TRUE(is_known_config_key("logger::Verbose"));
  EXPECT_TRUE(is_known_config_key("logger::level"));
  EXPECT_TRUE(is_known_config_key("Verbose"));
  EXPECT_TRUE(is_known_config_key("logger::LogFileName"));  // plugins fall back to the logger section
  EXPECT_TRUE(is_known_config_key("file_output:second:LogPath"));
  EXPECT_TRUE(is_known_config_key("load:memory_output"));
  EXPECT_TRUE(is_known_config_key("custom::Anything"));  // sections of other plugins are not checked

  EXPECT_FALSE(is_known_config_key("logger::Verbos"));
  EXPECT_FALSE(is_known_config_key("file_output::LogFile"));
  EXPECT_FALSE(is_known_config_key("HdrFormatt"));
}

TEST(config_keys, every_entry_is_documented) {
  size_t count = 0;
  const config_key_info* keys = config_keys(count);
  ASSERT_GT(count, 10u);
  for (size_t i = 0; i < count; i++) {
    EXPECT_TRUE(keys[i].section && *keys[i].section) << i;
    EXPECT_TRUE(keys[i].name && *keys[i].name) << i;
    EXPECT_TRUE(keys[i].description && *keys[i].description) << keys[i].name;
    EXPECT_EQ(&keys[i], find_config_key(keys[i].section, keys[i].name)) << keys[i].name;
  }
}

TEST(config_keys, plugin_short_names) {
  EXPECT_EQ("console_output", plugin_type_by_short_name("console"));
  EXPECT_EQ("file_output", plugin_type_by_short_name("file"));
  EXPECT_EQ("crashhandler_cmd", plugin_type_by_short_name("crash_handler"));
  EXPECT_EQ("memory_output", plugin_type_by_short_name("memory_output"));
}

TEST(config_keys, canonicalize_keeps_alias_and_adds_canonical) {
  logging::cfg::KeyValueTypeList config;
  config.push_back(logging::cfg::KeyValueType("logger::level", "error"));
  config.push_back(logging::cfg::KeyValueType("logger::Verbose", "31"));
  config.push_back(logging::cfg::KeyValueType("file_output::max_size", "2K"));
  canonicalize_config(config);

  EXPECT_EQ("error", cfg::get_value(config, "logger::level"));
  EXPECT_EQ("3", cfg::get_value(config, "logger::Verbose"));
  EXPECT_EQ("2048", cfg::get_value(config, "file_output::ScrollFileSize"));
}

TEST(config_keys, assignments) {
  logging::cfg::KeyValueTypeList out;
  parse_config_assignments(" level = debug ;file_output::path=/tmp/x\nbroken; =empty;sys_info=0;", out);
  ASSERT_EQ(3u, out.size());
  EXPECT_EQ("debug", cfg::get_value(out, "level"));
  EXPECT_EQ("/tmp/x", cfg::get_value(out, "file_output::path"));
  EXPECT_EQ("0", cfg::get_value(out, "sys_info"));
}

}  // namespace
