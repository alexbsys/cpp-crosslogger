// Verbose level filtering at the logger and output level.
#include "../support/test_support.h"

using test::capture;

namespace {

class verbose_test : public test::logger_test {
 protected:
  void log_all_levels() {
    LOG_DEBUG("d");
    LOG_INFO("i");
    LOG_WARNING("w");
    LOG_ERROR("e");
    LOG_FATAL("f");
    test::sync_logger();
  }
};

TEST_F(verbose_test, level_values_are_bit_flags) {
  EXPECT_EQ(1, LOGGER_VERBOSE_FATAL);
  EXPECT_EQ(2, LOGGER_VERBOSE_ERROR);
  EXPECT_EQ(4, LOGGER_VERBOSE_WARNING);
  EXPECT_EQ(8, LOGGER_VERBOSE_INFO);
  EXPECT_EQ(16, LOGGER_VERBOSE_DEBUG);
  EXPECT_EQ(3, LOGGER_VERBOSE_FATAL_ERROR);
  EXPECT_EQ(31, LOGGER_VERBOSE_ALL);
  EXPECT_EQ(15, LOGGER_VERBOSE_NORMAL);
  EXPECT_EQ(0, LOGGER_VERBOSE_MUTE);
}

TEST_F(verbose_test, everything_passes_by_default) {
  log_all_levels();
  EXPECT_EQ(5u, capture::texts().size());
}

TEST_F(verbose_test, logger_mask_filters_messages) {
  LOG_SET_CONFIG_PARAM("logger::Verbose", std::to_string(LOGGER_VERBOSE_FATAL | LOGGER_VERBOSE_WARNING).c_str());
  log_all_levels();

  std::vector<std::string> texts = capture::texts();
  ASSERT_EQ(2u, texts.size());
  EXPECT_EQ("w", texts[0]);
  EXPECT_EQ("f", texts[1]);
}

TEST_F(verbose_test, mute_drops_everything) {
  LOG_SET_CONFIG_PARAM("logger::Verbose", "0");
  log_all_levels();
  EXPECT_TRUE(capture::texts().empty());
}

TEST_F(verbose_test, output_mask_filters_only_that_output) {
  LOG_SET_CONFIG_PARAM("logger::LoadPlugins", "builtin memory_output memory_output:errors");
  LOG_SET_CONFIG_PARAM("memory_output:errors:Verbose", std::to_string(LOGGER_VERBOSE_FATAL_ERROR).c_str());
  log_all_levels();

  EXPECT_EQ(5u, capture::texts().size());
  std::vector<std::string> errors = capture::texts("errors");
  ASSERT_EQ(2u, errors.size());
  EXPECT_EQ("e", errors[0]);
  EXPECT_EQ("f", errors[1]);
}

TEST_F(verbose_test, mask_can_be_changed_at_runtime) {
  LOG_SET_CONFIG_PARAM("logger::Verbose", "0");
  LOG_INFO("hidden");
  LOG_SET_CONFIG_PARAM("logger::Verbose", "255");
  LOG_INFO("visible");
  test::sync_logger();

  std::vector<std::string> texts = capture::texts();
  ASSERT_EQ(1u, texts.size());
  EXPECT_EQ("visible", texts[0]);
}

}  // namespace
