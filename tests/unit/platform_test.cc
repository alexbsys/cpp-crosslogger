// Platform layer contract, checked on the host platform.
#include <log/platform/platform.h>
#include <log/platform/stacktrace.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <fstream>
#include <thread>

namespace platform = logging::detail::platform;

namespace {

std::string file_name_of(const std::string& path) {
  size_t pos = path.find_last_of("\\/");
  return pos == std::string::npos ? path : path.substr(pos + 1);
}

TEST(platform, local_time_matches_c_time) {
  struct tm now;
  int ms = -1;
  time_t before = time(NULL);
  platform::local_time(now, ms);
  time_t after = time(NULL);

  EXPECT_GE(ms, 0);
  EXPECT_LT(ms, 1000);
  struct tm tb = *localtime(&before);
  struct tm ta = *localtime(&after);
  EXPECT_TRUE(now.tm_year == tb.tm_year || now.tm_year == ta.tm_year);
  EXPECT_TRUE(now.tm_mday == tb.tm_mday || now.tm_mday == ta.tm_mday);
  EXPECT_TRUE(now.tm_min == tb.tm_min || now.tm_min == ta.tm_min);
}

TEST(platform, ids) {
  EXPECT_NE(0u, platform::process_id());
  unsigned long main_tid = platform::thread_id();
  EXPECT_NE(0u, main_tid);
  EXPECT_EQ(main_tid, platform::thread_id());

  unsigned long other_tid = 0;
  std::thread([&other_tid] { other_tid = platform::thread_id(); }).join();
  EXPECT_NE(0u, other_tid);
  EXPECT_NE(main_tid, other_tid);
}

TEST(platform, thread_name_does_not_crash) {
  std::thread([] { platform::set_current_thread_name("cl-test-thread"); }).join();
  platform::set_current_thread_name(NULL);
}

TEST(platform, executable_and_module_paths) {
  std::string exe = platform::executable_path();
  EXPECT_NE(std::string::npos, file_name_of(exe).find("logger_tests")) << exe;

  // this function is part of the executable
  EXPECT_EQ(exe, platform::module_path(reinterpret_cast<const void*>(&file_name_of)));
}

TEST(platform, directories) {
  EXPECT_FALSE(platform::current_directory().empty());
  EXPECT_FALSE(platform::temp_directory().empty());
  EXPECT_TRUE(platform::path_separator() == '/' || platform::path_separator() == '\\');

  std::string unknown;
  EXPECT_FALSE(platform::special_directory("NO_SUCH_DIR", unknown));
}

TEST(platform, file_operations) {
  const char sep = platform::path_separator();
  std::string dir = platform::current_directory() + sep + "platform_test_dir" + sep + "a" + sep + "b";
  platform::create_directories(dir);

  std::string file = dir + sep + "one.txt";
  { std::ofstream(file.c_str()) << "x"; }

  std::vector<std::string> names;
  ASSERT_TRUE(platform::list_directory(dir, names));
  ASSERT_EQ(1u, names.size());
  EXPECT_EQ("one.txt", names[0]);

  std::string moved = dir + sep + "two.txt";
  platform::move_file(file, moved);
  ASSERT_TRUE(platform::list_directory(dir, names));
  ASSERT_EQ(1u, names.size());
  EXPECT_EQ("two.txt", names[0]);

  // move replaces an existing destination
  { std::ofstream(file.c_str()) << "y"; }
  platform::move_file(file, moved);
  ASSERT_TRUE(platform::list_directory(dir, names));
  EXPECT_EQ(1u, names.size());

  platform::delete_file(moved);
  ASSERT_TRUE(platform::list_directory(dir, names));
  EXPECT_TRUE(names.empty());
}

TEST(platform, modules_include_executable) {
  std::list<logging::detail::module_entry_t> modules;
  ASSERT_TRUE(platform::query_modules(modules));
  ASSERT_FALSE(modules.empty());

  std::string exe_name = file_name_of(platform::executable_path());
  bool found = false;
  for (std::list<logging::detail::module_entry_t>::iterator it = modules.begin(); it != modules.end(); ++it)
    if (it->module_name == exe_name) found = true;
  EXPECT_TRUE(found) << exe_name;
}

TEST(platform, query_page) {
  static int data_variable = 1;
  int access = 0;
  ASSERT_TRUE(platform::query_page(reinterpret_cast<intptr_t>(&data_variable), access));
  EXPECT_TRUE(access & platform::kPageRead);
  EXPECT_TRUE(access & platform::kPageWrite);
}

TEST(platform, allocate_page_at_fixed_address) {
  const intptr_t base = 0x05420000;
  const size_t size = 0x1000;

  void* page = NULL;
  intptr_t address = base;
  for (int i = 0; i < 16 && !page; i++, address += 0x100000) page = platform::allocate_page_at(address, size);
  ASSERT_TRUE(page != NULL);
  EXPECT_EQ(address - 0x100000, reinterpret_cast<intptr_t>(page));

  int access = 0;
  ASSERT_TRUE(platform::query_page(reinterpret_cast<intptr_t>(page), access));
  EXPECT_EQ(platform::kPageRead | platform::kPageWrite, access & (platform::kPageRead | platform::kPageWrite));
  EXPECT_EQ(0, *static_cast<int*>(page));

  // the address is taken now
  EXPECT_TRUE(platform::allocate_page_at(reinterpret_cast<intptr_t>(page), size) == NULL);

  EXPECT_TRUE(platform::free_page(page, size));
  EXPECT_FALSE(platform::query_page(reinterpret_cast<intptr_t>(page), access));
}

TEST(platform, executable_teardown_is_process_exit) {
  EXPECT_TRUE(platform::module_teardown_is_process_exit(reinterpret_cast<const void*>(&file_name_of)));
}

TEST(platform, console_and_debug_output) {
  platform::console_write(8, "platform console line\n");
  platform::debug_output("platform debug line\n");
}

TEST(platform, query_module_of_own_code) {
  logging::detail::module_entry_t module;
  ASSERT_TRUE(platform::query_module(reinterpret_cast<const void*>(&file_name_of), module));
  EXPECT_EQ(platform::executable_path(), module.image_name);
  EXPECT_EQ(file_name_of(platform::executable_path()), module.module_name);
}

std::string stack_from_nested_call(int skip) { return platform::current_stack_trace(skip, std::string()); }

TEST(platform, current_stack_trace_has_frames) {
  std::string trace = stack_from_nested_call(0);
  EXPECT_GE(std::count(trace.begin(), trace.end(), '\n'), 3) << trace;

  // skipping frames shortens the trace
  std::string shorter = stack_from_nested_call(1);
  EXPECT_LT(std::count(shorter.begin(), shorter.end(), '\n'), std::count(trace.begin(), trace.end(), '\n'))
      << trace << "\n----\n" << shorter;
}

TEST(platform, context_stack_trace_without_context_is_empty) {
  EXPECT_EQ(std::string(), platform::context_stack_trace(NULL, 0, std::string()));
}

TEST(platform, exception_code_text) {
#if defined(_WIN32)
  EXPECT_STREQ("ACCESS VIOLATION", platform::exception_code_text(EXCEPTION_ACCESS_VIOLATION));
#else
  EXPECT_STREQ("", platform::exception_code_text(0xC0000005UL));
#endif
}

TEST(platform, missing_registry_key) {
  std::vector<std::pair<std::string, std::string> > values;
  EXPECT_FALSE(platform::read_registry_tree("HKCU\\Software\\crosslogger_test_missing\\Logging", values));
  EXPECT_FALSE(platform::read_registry_tree("no_root_separator", values));
  EXPECT_TRUE(values.empty());
}

#if defined(_WIN32)
TEST(platform, read_registry_tree) {
  const char* kKey = "Software\\crosslogger_platform_test";
  HKEY key, sub;
  ASSERT_EQ(ERROR_SUCCESS, RegCreateKeyExA(HKEY_CURRENT_USER, kKey, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &key, NULL));
  ASSERT_EQ(ERROR_SUCCESS, RegCreateKeyExA(key, "file_output", 0, NULL, 0, KEY_ALL_ACCESS, NULL, &sub, NULL));
  DWORD verbose = 31;
  RegSetValueExA(key, "Verbose", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&verbose), sizeof(verbose));
  RegSetValueExA(sub, "LogFileName", 0, REG_SZ, reinterpret_cast<const BYTE*>("app.log"), 8);
  RegCloseKey(sub);
  RegCloseKey(key);

  std::vector<std::pair<std::string, std::string> > values;
  bool ok = platform::read_registry_tree(std::string("HKCU\\") + kKey, values);

  RegDeleteKeyA(HKEY_CURRENT_USER, (std::string(kKey) + "\\file_output").c_str());
  RegDeleteKeyA(HKEY_CURRENT_USER, kKey);

  ASSERT_TRUE(ok);
  std::sort(values.begin(), values.end());
  ASSERT_EQ(2u, values.size());
  EXPECT_EQ("Verbose", values[0].first);
  EXPECT_EQ("31", values[0].second);
  EXPECT_EQ("file_output:LogFileName", values[1].first);
  EXPECT_EQ("app.log", values[1].second);
}
#endif

}  // namespace
