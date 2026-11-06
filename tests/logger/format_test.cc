// Header template and message text formatting.
#include "../support/test_support.h"

#include <ctime>
#include <regex>
#include <thread>

using test::capture;

namespace {

class format_test : public test::logger_test {
 protected:
  // Logs one INFO message with the given header template and returns its header.
  std::string header_of(const char* hdr_format, const char* text = "msg") {
    capture::clear();
    LOG_SET_CONFIG_PARAM("logger::HdrFormat", hdr_format);
    LOG_INFO("%s", text);
    test::sync_logger();
    std::vector<test::record> recs = capture::records();
    if (recs.empty()) return "<no record>";
    return recs.back().hdr;
  }
};

TEST_F(format_test, verbose_names) {
  LOG_DEBUG("d");
  LOG_INFO("i");
  LOG_WARNING("w");
  LOG_ERROR("e");
  LOG_FATAL("f");
  test::sync_logger();

  std::vector<std::string> lines = capture::lines();
  ASSERT_EQ(5u, lines.size());
  EXPECT_EQ("[DEBUG] d", lines[0]);
  EXPECT_EQ("[INFO] i", lines[1]);
  EXPECT_EQ("[WARNING] w", lines[2]);
  EXPECT_EQ("[ERROR] e", lines[3]);
  EXPECT_EQ("[FATAL] f", lines[4]);
}

TEST_F(format_test, verbose_numeric_value) {
  EXPECT_EQ("8", header_of("$(v)"));
}

TEST_F(format_test, session_starts_with_empty_record) {
  LOG_INFO("first");
  test::sync_logger();

  std::vector<test::record> all = capture::all();
  ASSERT_GE(all.size(), 2u);
  EXPECT_EQ("", all[0].hdr);
  EXPECT_EQ("", all[0].text);
  EXPECT_EQ("first", all.back().text);
}

TEST_F(format_test, empty_header_means_text_only) {
  EXPECT_EQ("", header_of(""));
  EXPECT_EQ("msg", capture::lines().back());
}

TEST_F(format_test, date_tokens_padded) {
  time_t before = time(NULL);
  std::string hdr = header_of("$(yyyy)-$(MM)-$(dd) $(hh):$(mm):$(ss).$(ttt)");
  time_t after = time(NULL);

  ASSERT_TRUE(std::regex_match(hdr, std::regex("\\d{4}-\\d{2}-\\d{2} \\d{2}:\\d{2}:\\d{2}\\.\\d{3}"))) << hdr;

  struct tm tb = *localtime(&before);
  struct tm ta = *localtime(&after);
  int year = atoi(hdr.substr(0, 4).c_str());
  int month = atoi(hdr.substr(5, 2).c_str());
  int day = atoi(hdr.substr(8, 2).c_str());
  int hour = atoi(hdr.substr(11, 2).c_str());
  int minute = atoi(hdr.substr(14, 2).c_str());

  EXPECT_TRUE(year == tb.tm_year + 1900 || year == ta.tm_year + 1900);
  EXPECT_TRUE(month == tb.tm_mon + 1 || month == ta.tm_mon + 1);
  EXPECT_TRUE(day == tb.tm_mday || day == ta.tm_mday);
  EXPECT_TRUE(hour == tb.tm_hour || hour == ta.tm_hour);
  EXPECT_TRUE(minute == tb.tm_min || minute == ta.tm_min);
}

TEST_F(format_test, date_tokens_unpadded) {
  std::string hdr = header_of("$(yy)|$(M)|$(d)|$(h)|$(m)|$(s)|$(t)");
  EXPECT_TRUE(std::regex_match(hdr, std::regex("\\d{2}\\|\\d{1,2}\\|\\d{1,2}\\|\\d{1,2}\\|\\d{1,2}\\|\\d{1,2}\\|\\d{1,3}")))
      << hdr;
}

TEST_F(format_test, process_id) {
  EXPECT_EQ(std::to_string(test::current_pid()), header_of("$(PID)"));
}

TEST_F(format_test, thread_id_differs_between_threads) {
  std::string main_tid = header_of("$(TID)");
  EXPECT_TRUE(std::regex_match(main_tid, std::regex("\\d+"))) << main_tid;
  EXPECT_EQ(main_tid, header_of("$(TID)"));

  capture::clear();
  std::thread([] { LOG_INFO("from thread"); }).join();
  test::sync_logger();
  std::vector<test::record> recs = capture::records();
  ASSERT_EQ(1u, recs.size());
  EXPECT_NE(main_tid, recs[0].hdr);
}

TEST_F(format_test, source_location_tokens) {
  capture::clear();
  LOG_SET_CONFIG_PARAM("logger::HdrFormat", "$(function)|$(srcfile)|$(line)");
  int line = __LINE__ + 1;
  LOG_INFO("where");
  test::sync_logger();

  std::vector<test::record> recs = capture::records();
  ASSERT_EQ(1u, recs.size());
  std::string expected_prefix = std::string(__FUNCTION__) + "|";
  EXPECT_EQ(0u, recs[0].hdr.find(expected_prefix)) << recs[0].hdr;
  EXPECT_NE(std::string::npos, recs[0].hdr.find("format_test.cc|")) << recs[0].hdr;
  EXPECT_EQ(std::to_string(line), recs[0].hdr.substr(recs[0].hdr.rfind('|') + 1));
}

TEST_F(format_test, header_cache_tracks_line_changes) {
  LOG_SET_CONFIG_PARAM("logger::HdrFormat", "$(line)");
  capture::clear();
  for (int i = 0; i < 2; i++) {
    LOG_INFO("a");
    LOG_INFO("b");
  }
  test::sync_logger();

  std::vector<test::record> recs = capture::records();
  ASSERT_EQ(4u, recs.size());
  EXPECT_NE(recs[0].hdr, recs[1].hdr);
  EXPECT_EQ(recs[0].hdr, recs[2].hdr);
  EXPECT_EQ(recs[1].hdr, recs[3].hdr);
}

TEST_F(format_test, module_tokens_name_the_calling_binary) {
  std::string module = header_of("$(module)");
  std::string full = header_of("$(MODULE)");
  EXPECT_FALSE(module.empty());
  EXPECT_NE(std::string::npos, module.find("logger_tests")) << module;
  EXPECT_NE(std::string::npos, full.find(module)) << full;
}

TEST_F(format_test, unknown_tokens_are_kept) {
  EXPECT_EQ("$(unknown) [$(V", header_of("$(unknown) [$(V"));
}

TEST_F(format_test, header_change_applies_immediately) {
  EXPECT_EQ("<INFO>", header_of("<$(V)>"));
  EXPECT_EQ("{8}", header_of("{$(v)}"));
}

TEST_F(format_test, text_macros_off_by_default) {
  capture::clear();
  LOG_INFO("$(V) text");
  test::sync_logger();
  EXPECT_EQ("$(V) text", capture::texts().back());
}

TEST_F(format_test, text_macros_when_enabled) {
  LOG_SET_CONFIG_PARAM("logger::ProcessMacroInLogText", "1");
  capture::clear();
  LOG_WARNING("$(V) text");
  test::sync_logger();
  EXPECT_EQ("WARNING text", capture::texts().back());
}

TEST_F(format_test, printf_arguments) {
  capture::clear();
  LOG_INFO("int=%d str=%s hex=%x HEX=%X char=%c pct=%%", -42, "abc", 255, 255, 'z');
  LOG_INFO("%5d|%-5d|%05d", 42, 42, 42);
  LOG_INFO("%lld %llu %zu", -1234567812345678LL, 1234567812345678ULL, sizeof(int));
  LOG_INFO("%.3s|%.*s", "abcdef", 2, "xyz");
  LOG_INFO("%.2f", 10.25);
  test::sync_logger();

  std::vector<std::string> texts = capture::texts();
  ASSERT_EQ(5u, texts.size());
  EXPECT_EQ("int=-42 str=abc hex=ff HEX=FF char=z pct=%", texts[0]);
  EXPECT_EQ("   42|42   |00042", texts[1]);
  EXPECT_EQ("-1234567812345678 1234567812345678 4", texts[2]);
  EXPECT_EQ("abc|xy", texts[3]);
  EXPECT_EQ("10.25", texts[4]);
}

TEST_F(format_test, long_messages_are_not_truncated) {
  std::string big(5000, 'x');
  capture::clear();
  LOG_INFO("%s|%s", big.c_str(), big.c_str());
  test::sync_logger();
  ASSERT_EQ(1u, capture::texts().size());
  EXPECT_EQ(big + "|" + big, capture::texts()[0]);
}

TEST_F(format_test, null_string_argument) {
  capture::clear();
  LOG_INFO("%s", (const char*)NULL);
  test::sync_logger();
  EXPECT_EQ("(null)", capture::texts().back());
}

}  // namespace
