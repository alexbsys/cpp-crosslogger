// Own printf implementation (LOG_USE_OWN_VSNPRINTF).
#include "../support/test_log_config.h"

#include <log/logger.h>
#include <log/detail/logger_xprintf.h>

#include <gtest/gtest.h>

#include <string>

namespace {

template <typename... Args>
std::string fmt(const char* format, Args... args) {
  char buf[256];
  int len = logging::detail::str::xsnprintf(buf, sizeof(buf), format, args...);
  if (len < 0) return "<overflow>";
  return std::string(buf, static_cast<size_t>(len));
}

TEST(xprintf, integers) {
  EXPECT_EQ("1234", fmt("%d", 1234));
  EXPECT_EQ("-200", fmt("%i", -200));
  EXPECT_EQ("  -200,  5%", fmt("%6d,%3d%%", -200, 5));
  EXPECT_EQ("100   ", fmt("%-6u", 100u));
  EXPECT_EQ("12345678", fmt("%ld", 12345678L));
  EXPECT_EQ("4294967295", fmt("%u", 4294967295u));
  EXPECT_EQ("-2147483648", fmt("%d", (int)-2147483647 - 1));
}

TEST(xprintf, radix) {
  EXPECT_EQ("00a3", fmt("%04x", 0xA3));
  EXPECT_EQ("00123ABC", fmt("%08LX", 0x123ABCLL));
  EXPECT_EQ("0101010100001111", fmt("%016b", 0x550F));
  EXPECT_EQ("17", fmt("%o", 15));
  EXPECT_EQ("001A", fmt("%.4X", 0x1A));
  EXPECT_EQ("0000", fmt("%.4X", 0));
  EXPECT_EQ("-007", fmt("%.3d", -7));
}

TEST(xprintf, int64) {
  EXPECT_EQ("1234567812345678", fmt("%lld", 1234567812345678LL));
  EXPECT_EQ("-1234567812345678", fmt("%lld", -1234567812345678LL));
  EXPECT_EQ("18446744073709551615", fmt("%llu", 18446744073709551615ULL));
  EXPECT_EQ(std::to_string(sizeof(int)), fmt("%zu", sizeof(int)));
}

TEST(xprintf, strings_and_chars) {
  EXPECT_EQ("String", fmt("%s", "String"));
  EXPECT_EQ("abc ", fmt("%-4s", "abc"));
  EXPECT_EQ(" abc", fmt("%4s", "abc"));
  EXPECT_EQ("Hel", fmt("%.*s", 3, "Hello"));
  EXPECT_EQ("He", fmt("%.2s", "Hello"));
  EXPECT_EQ("a", fmt("%c", 'a'));
  EXPECT_EQ("(null)", fmt("%s", (const char*)NULL));
  EXPECT_EQ("wide", fmt("%ws", L"wide"));
}

TEST(xprintf, floats) {
  EXPECT_EQ("10.25", fmt("%.2f", 10.25));
  EXPECT_EQ("-1.5", fmt("%f", -1.5));
  EXPECT_EQ("3.125", fmt("%f", 3.125));
}

TEST(xprintf, pointer_is_hex) {
  std::string p = fmt("%p", (void*)0x1234);
  EXPECT_EQ("1234", p.substr(p.size() - 4));
}

TEST(xprintf, unknown_specifier_is_literal) { EXPECT_EQ("q", fmt("%q")); }

TEST(xprintf, overflow_reports_error) {
  char buf[4];
  EXPECT_LT(logging::detail::str::xsnprintf(buf, sizeof(buf), "%s", "too long"), 0);
}

TEST(xprintf, exact_fit) {
  char buf[4];
  EXPECT_EQ(3, logging::detail::str::xsnprintf(buf, sizeof(buf), "%s", "abc"));
  EXPECT_STREQ("abc", buf);
}

}  // namespace
