// Config key/value helpers used by all plugins.
#include "../support/test_log_config.h"

#include <log/logger.h>
#include <log/detail/logger_cfgfn.h>

#include <gtest/gtest.h>

namespace {

using logging::cfg::KeyValueTypeList;
namespace cfg = logging::detail::cfg;

TEST(config_lookup, set_and_get) {
  KeyValueTypeList kv;
  cfg::set_value(kv, "a", "1");
  cfg::set_value(kv, "a", "2");
  EXPECT_EQ(1u, kv.size());
  EXPECT_EQ("2", cfg::get_value(kv, "a"));
  EXPECT_EQ("def", cfg::get_value(kv, "missing", "def"));
}

TEST(config_lookup, order) {
  KeyValueTypeList kv;
  cfg::set_value(kv, "Key", "bare");
  EXPECT_EQ("bare", cfg::get_logcfg_string(kv, "out", "n", "Key"));
  cfg::set_value(kv, "::Key", "nosection");
  EXPECT_EQ("nosection", cfg::get_logcfg_string(kv, "out", "n", "Key"));
  cfg::set_value(kv, "logger::Key", "logger");
  EXPECT_EQ("logger", cfg::get_logcfg_string(kv, "out", "n", "Key"));
  cfg::set_value(kv, "out::Key", "type");
  EXPECT_EQ("type", cfg::get_logcfg_string(kv, "out", "n", "Key"));
  cfg::set_value(kv, "out:n:Key", "qualified");
  EXPECT_EQ("qualified", cfg::get_logcfg_string(kv, "out", "n", "Key"));

  // another instance of the same type falls back to the type section
  EXPECT_EQ("type", cfg::get_logcfg_string(kv, "out", "other", "Key"));
}

TEST(config_lookup, int_values) {
  KeyValueTypeList kv;
  EXPECT_EQ(7, cfg::get_logcfg_int(kv, "t", "", "Num", 7));
  cfg::set_value(kv, "t::Num", "12");
  EXPECT_EQ(12, cfg::get_logcfg_int(kv, "t", "", "Num", 7));
  cfg::set_value(kv, "t::Num", "0");
  EXPECT_EQ(0, cfg::get_logcfg_int(kv, "t", "", "Num", 7));
}

TEST(config_lookup, keys_are_case_sensitive) {
  KeyValueTypeList kv;
  cfg::set_value(kv, "logger::Verbose", "1");
  bool found = true;
  cfg::get_logcfg_string(kv, "logger", "", "verbose", "", &found);
  EXPECT_FALSE(found);
}

}  // namespace
