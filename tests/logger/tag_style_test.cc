// LOG_TAG_STYLE 1: LOG_DEBUG(tag, format, ...). The other test sources use
// the default style, the switch is per translation unit.
#define LOG_TAG_STYLE 1
#include "../support/test_support.h"

#include <string>

using test::capture;

namespace {

class tag_style_test : public test::logger_test {};

TEST_F(tag_style_test, tag_goes_in_front_of_the_text) {
  static const char* TAG = "NET";
  LOG_DEBUG(TAG, "connected %d", 5);
  LOG_INFO(TAG, "i");
  LOG_WARNING(TAG, "w");
  LOG_ERROR(TAG, "e");
  LOG_FATAL(TAG, "f %s", "x");
  test::sync_logger();

  std::vector<std::string> lines = capture::lines();
  ASSERT_EQ(5u, lines.size());
  EXPECT_EQ("[DEBUG] NET connected 5", lines[0]);
  EXPECT_EQ("[INFO] NET i", lines[1]);
  EXPECT_EQ("[WARNING] NET w", lines[2]);
  EXPECT_EQ("[ERROR] NET e", lines[3]);
  EXPECT_EQ("[FATAL] NET f x", lines[4]);
}

TEST_F(tag_style_test, same_text_as_a_glued_literal) {
  LOG_INFO("NET", "value %d", 7);
  LOG_TEXT(LOGGER_VERBOSE_INFO, "NET " "value %d", 7);  // what style 0 makes of LOG_INFO(LOGTAG "value %d", 7)
  test::sync_logger();
  std::vector<std::string> texts = capture::texts();
  ASSERT_EQ(2u, texts.size());
  EXPECT_EQ(texts[1], texts[0]);
}

TEST_F(tag_style_test, runtime_tag) {
  std::string tag = std::string("mod") + std::to_string(3);
  LOG_INFO(tag.c_str(), "x");
  test::sync_logger();
  ASSERT_EQ(1u, capture::texts().size());
  EXPECT_EQ("mod3 x", capture::texts()[0]);
}

TEST_F(tag_style_test, null_or_empty_tag_adds_nothing) {
  const char* none = NULL;
  LOG_INFO(none, "a %d", 1);
  LOG_INFO("", "b");
  test::sync_logger();
  std::vector<std::string> texts = capture::texts();
  ASSERT_EQ(2u, texts.size());
  EXPECT_EQ("a 1", texts[0]);
  EXPECT_EQ("b", texts[1]);
}

TEST_F(tag_style_test, percent_in_tag_is_literal) {
  LOG_INFO("50%", "%s", "done");
  LOG_INFO("%d%s", "plain");
  test::sync_logger();
  std::vector<std::string> texts = capture::texts();
  ASSERT_EQ(2u, texts.size());
  EXPECT_EQ("50% done", texts[0]);
  EXPECT_EQ("%d%s plain", texts[1]);
}

TEST_F(tag_style_test, long_tag_and_format) {
  std::string tag(300, 't');
  std::string format(400, 'f');
  format += " %d";
  LOG_INFO(tag.c_str(), format.c_str(), 42);
  test::sync_logger();
  ASSERT_EQ(1u, capture::texts().size());
  EXPECT_EQ(tag + " " + std::string(400, 'f') + " 42", capture::texts()[0]);
}

TEST_F(tag_style_test, verbose_filter_applies) {
  LOG_SET_CONFIG_PARAM("logger::Verbose", "0");
  LOG_ERROR("NET", "hidden");
  test::sync_logger();
  EXPECT_TRUE(capture::texts().empty());
}

TEST(tag_style_format, builds_tagged_format) {
  char buf[16];
  char* heap;
  EXPECT_STREQ("T fmt", logging_tagged_format(buf, sizeof(buf), "T", "fmt", &heap));
  EXPECT_TRUE(heap == NULL);
  EXPECT_STREQ("a%%b x", logging_tagged_format(buf, sizeof(buf), "a%b", "x", &heap));
  EXPECT_STREQ("fmt", logging_tagged_format(buf, sizeof(buf), NULL, "fmt", &heap));
  EXPECT_STREQ("", logging_tagged_format(buf, sizeof(buf), "", NULL, &heap));

  const char* big = logging_tagged_format(buf, sizeof(buf), "a long tag", "and a long format", &heap);
  EXPECT_STREQ("a long tag and a long format", big);
  EXPECT_TRUE(heap == big);
  free(heap);
}

}  // namespace
