// Helpers shared by the logger tests: an in-memory output plugin and a
// fixture that recreates the logger with a known configuration for every test.
#pragma once

#include "test_log_config.h"

#include <log/logger.h>
#include <log/plugins/logger_register_builtin_plugin.h>

#include <gtest/gtest.h>

#include <mutex>
#include <string>
#include <vector>

namespace test {

struct record {
  int verb_level;
  std::string hdr;
  std::string text;
};

// Process-wide sink for everything written by memory_output plugin instances.
class capture {
 public:
  static void push(const std::string& instance, int verb_level, const std::string& hdr, const std::string& text);
  static void clear();

  // All records, including the empty record the logger writes at session start.
  static std::vector<record> all(const std::string& instance = std::string());

  // Records with a non-empty header or text.
  static std::vector<record> records(const std::string& instance = std::string());

  // Texts of records(), the most common thing tests compare.
  static std::vector<std::string> texts(const std::string& instance = std::string());

  // "hdr text" lines exactly as the file output would write them (without '\n').
  static std::vector<std::string> lines(const std::string& instance = std::string());

  static size_t flush_count();
  static void count_flush();
};

// Output plugin that stores records in test::capture.
// Instance name selects a separate stream: "memory_output:second".
class memory_output_plugin : public logging::logger_output_plugin_interface {
 public:
  explicit memory_output_plugin(const char* name = NULL);

  const char* type() const LOG_METHOD_OVERRIDE { return "memory_output"; }
  const char* name() const LOG_METHOD_OVERRIDE { return name_.c_str(); }

  void config_updated(const logging::cfg::KeyValueTypeList& config) LOG_METHOD_OVERRIDE;
  void write(int verb_level, const std::string& hdr, const std::string& what) LOG_METHOD_OVERRIDE;
  void flush(bool wait_ack) LOG_METHOD_OVERRIDE;

 private:
  std::string name_;
  int verbose_level_;
};

class memory_output_plugin_factory
    : public logging::logger_plugin_default_factory<memory_output_plugin> {
 public:
  memory_output_plugin_factory()
      : logging::logger_plugin_default_factory<memory_output_plugin>("memory_output",
                                                                     logging::kLogPluginTypeOutput) {}
};

// Factories live for the whole process, the logger does not own them.
logging::logger_plugin_factory_interface* builtin_factory();
logging::logger_plugin_factory_interface* memory_factory();

// Drops the current logger instance; unlike LOG_SHUTDOWN not final, a new one
// is created on next use.
void release_logger();

// Recreates the logger: registers builtin + memory_output factories and applies
// a deterministic base configuration (header "[$(V)]", no sysinfo, memory output).
void reset_logger(const char* load_plugins = "builtin memory_output");

// Waits until everything logged so far reached the outputs.
void sync_logger();

std::string current_dir();
std::string read_file(const std::string& path);
std::vector<std::string> read_lines(const std::string& path, bool skip_empty = true);
bool file_exists(const std::string& path);
void remove_file(const std::string& path);
unsigned long current_pid();

class logger_test : public ::testing::Test {
 protected:
  void SetUp() override {
    capture::clear();
    reset_logger();
  }

  void TearDown() override { release_logger(); }
};

}  // namespace test
