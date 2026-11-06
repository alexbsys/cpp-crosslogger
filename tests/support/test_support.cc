#include "test_support.h"

#include <fstream>
#include <sstream>

#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#else
#include <unistd.h>
#endif

namespace test {

namespace {

struct capture_state {
  std::mutex lock;
  std::vector<std::pair<std::string, record> > records;
  size_t flushes = 0;
};

capture_state& state() {
  static capture_state* s = new capture_state();  // outlives the logger at exit
  return *s;
}

}  // namespace

void capture::push(const std::string& instance, int verb_level, const std::string& hdr, const std::string& text) {
  std::lock_guard<std::mutex> guard(state().lock);
  record r;
  r.verb_level = verb_level;
  r.hdr = hdr;
  r.text = text;
  state().records.push_back(std::make_pair(instance, r));
}

void capture::clear() {
  std::lock_guard<std::mutex> guard(state().lock);
  state().records.clear();
  state().flushes = 0;
}

std::vector<record> capture::all(const std::string& instance) {
  std::lock_guard<std::mutex> guard(state().lock);
  std::vector<record> result;
  for (size_t i = 0; i < state().records.size(); i++)
    if (state().records[i].first == instance) result.push_back(state().records[i].second);
  return result;
}

std::vector<record> capture::records(const std::string& instance) {
  std::vector<record> result;
  std::vector<record> everything = all(instance);
  for (size_t i = 0; i < everything.size(); i++)
    if (!everything[i].hdr.empty() || !everything[i].text.empty()) result.push_back(everything[i]);
  return result;
}

std::vector<std::string> capture::texts(const std::string& instance) {
  std::vector<std::string> result;
  std::vector<record> recs = records(instance);
  for (size_t i = 0; i < recs.size(); i++) result.push_back(recs[i].text);
  return result;
}

std::vector<std::string> capture::lines(const std::string& instance) {
  std::vector<std::string> result;
  std::vector<record> recs = records(instance);
  for (size_t i = 0; i < recs.size(); i++)
    result.push_back(recs[i].hdr.empty() ? recs[i].text : recs[i].hdr + " " + recs[i].text);
  return result;
}

size_t capture::flush_count() {
  std::lock_guard<std::mutex> guard(state().lock);
  return state().flushes;
}

void capture::count_flush() {
  std::lock_guard<std::mutex> guard(state().lock);
  state().flushes++;
}

memory_output_plugin::memory_output_plugin(const char* name)
    : name_(name ? name : ""), verbose_level_(logging::logger_verbose_all) {}

void memory_output_plugin::config_updated(const logging::cfg::KeyValueTypeList& config) {
  verbose_level_ = logging::detail::cfg::get_logcfg_int(config, type(), name(), "Verbose",
                                                        logging::logger_verbose_all);
}

void memory_output_plugin::write(int verb_level, const std::string& hdr, const std::string& what) {
  if ((verb_level & verbose_level_) == 0) return;
  capture::push(name_, verb_level, hdr, what);
}

void memory_output_plugin::flush(bool) { capture::count_flush(); }

logging::logger_plugin_factory_interface* builtin_factory() { return logging::builtin_plugin_factory(); }

logging::logger_plugin_factory_interface* memory_factory() {
  static memory_output_plugin_factory* f = new memory_output_plugin_factory();
  return f;
}

void release_logger() { logging::_logger->reset(NULL, false); }

void reset_logger(const char* load_plugins) {
  release_logger();

  LOG_REGISTER_PLUGIN_FACTORY(builtin_factory());
  LOG_REGISTER_PLUGIN_FACTORY(memory_factory());

  LOG_SET_CONFIG_PARAM("logger::LogSysInfo", "0");
  LOG_SET_CONFIG_PARAM("logger::Verbose", "255");
  LOG_SET_CONFIG_PARAM("logger::HdrFormat", "[$(V)]");
  LOG_SET_CONFIG_PARAM("logger::LoadPlugins", load_plugins);
}

void sync_logger() { LOG_FLUSH(); }

std::string current_dir() {
  char buf[4096];
#ifdef _WIN32
  if (!_getcwd(buf, sizeof(buf))) buf[0] = 0;
#else
  if (!getcwd(buf, sizeof(buf))) buf[0] = 0;
#endif
  return buf;
}

std::string read_file(const std::string& path) {
  std::ifstream in(path.c_str(), std::ios::binary);
  std::stringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

std::vector<std::string> read_lines(const std::string& path, bool skip_empty) {
  std::vector<std::string> result;
  std::ifstream in(path.c_str());
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
    if (skip_empty && line.empty()) continue;
    result.push_back(line);
  }
  return result;
}

bool file_exists(const std::string& path) {
  std::ifstream in(path.c_str());
  return in.is_open();
}

void remove_file(const std::string& path) { std::remove(path.c_str()); }

unsigned long current_pid() {
#ifdef _WIN32
  return GetCurrentProcessId();
#else
  return static_cast<unsigned long>(getpid());
#endif
}

}  // namespace test
