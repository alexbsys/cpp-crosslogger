// The logger a module gets after LOG_SHUTDOWN: accepts every call and does nothing.
// It is never destroyed, so it stays valid in static destructors too.
#ifndef LOGGER_CORE_NULL_LOGGER_HEADER
#define LOGGER_CORE_NULL_LOGGER_HEADER

#include <log/logger_interfaces.h>
#include <log/logger_stream.h>

#include <new>

namespace logging {
namespace detail {

class null_logger : public logger_interface {
 public:
  static null_logger* instance() {
    // placement into static storage: no destructor runs at exit
    alignas(null_logger) static unsigned char storage[sizeof(null_logger)];
    static null_logger* object = new (storage) null_logger();
    return object;
  }

  unsigned int get_version() const LOG_METHOD_OVERRIDE { return 0x02010101; }

  bool set_storage_item(const char*, uint64_t, int64_t, void*,
                        void (*)(logger_interface*, const char*, uint64_t, int64_t, void*)) LOG_METHOD_OVERRIDE {
    return false;
  }
  bool unset_storage_item(const char*) LOG_METHOD_OVERRIDE { return false; }
  bool read_storage_item(const char*, uint64_t*, int64_t*, void**) const LOG_METHOD_OVERRIDE { return false; }

  void set_config_param(const char*, const char*) LOG_METHOD_OVERRIDE {}
  int get_config_param(const char*, char* buffer, int buffer_size) const LOG_METHOD_OVERRIDE {
    if (buffer && buffer_size > 0) *buffer = 0;
    return 0;
  }
  std::string process_config_macros_value(std::string val) const LOG_METHOD_OVERRIDE { return val; }

  bool is_master() const LOG_METHOD_OVERRIDE { return false; }

  void LOG_CDECL log(int, void*, const char*, const char*, int, const char*, ...) LOG_METHOD_OVERRIDE {}
  void log_args(int, void*, const char*, const char*, int, const char*, va_list) LOG_METHOD_OVERRIDE {}
  void log_cmd(int, int, void*, const char*, const char*, int, const void*, int) LOG_METHOD_OVERRIDE {}
  void log_cmd_args(int, int, void*, const char*, const char*, int, const void*, int, va_list) LOG_METHOD_OVERRIDE {}
  void LOG_CDECL log_cmd_vargs(int, int, void*, const char*, const char*, int, const void*, int,
                               ...) LOG_METHOD_OVERRIDE {}

  log_stream stream(int verb_level, void*, const char*, const char*, int) LOG_METHOD_OVERRIDE {
    return log_stream(NULL, verb_level);
  }

  void flush(bool) LOG_METHOD_OVERRIDE {}
  void reload_config() LOG_METHOD_OVERRIDE {}
  void dump_state(int) LOG_METHOD_OVERRIDE {}

  bool register_plugin_factory(logger_plugin_factory_interface*) LOG_METHOD_OVERRIDE { return false; }
  bool unregister_plugin_factory(logger_plugin_factory_interface*) LOG_METHOD_OVERRIDE { return false; }
  void get_registered_plugin_factories(std::vector<logger_plugin_factory_interface*>& factories) const
      LOG_METHOD_OVERRIDE {
    factories.clear();
  }

  /** Nothing to attach to: the plugin is deleted, as the ownership was handed over. */
  bool attach_plugin(logger_plugin_interface* plugin) LOG_METHOD_OVERRIDE {
    delete plugin;
    return false;
  }
  bool detach_plugin(logger_plugin_interface*) LOG_METHOD_OVERRIDE { return false; }

  int ref() LOG_METHOD_OVERRIDE { return 1; }
  int deref() LOG_METHOD_OVERRIDE { return 1; }
  int ref_counter() const LOG_METHOD_OVERRIDE { return 1; }

 private:
  null_logger() {}
};

}  // namespace detail
}  // namespace logging

#endif /*LOGGER_CORE_NULL_LOGGER_HEADER*/
