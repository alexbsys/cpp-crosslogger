// The in-process logger: logger_interface implemented on top of the core parts
//   config_store       configuration lists and the "logger" section values
//   header_template    record header rendering
//   module_resolver    caller address -> module for $(module)
//   plugin_registry    factories and plugin instances
//   record_dispatcher  delivery to outputs, synchronous or on a writer thread
//   storage            plugin key/value storage
#ifndef LOGGER_CORE_LOGGER_HEADER
#define LOGGER_CORE_LOGGER_HEADER

#include <log/logger_config.h>
#include <log/logger_interfaces.h>
#include <log/logger_stream.h>
#include <log/logger_verbose.h>

#include <log/core/config_store.h>
#include <log/core/header_template.h>
#include <log/core/module_resolver.h>
#include <log/core/plugin_registry.h>
#include <log/core/record_dispatcher.h>
#include <log/core/storage.h>
#include <log/detail/logger_strutils.h>
#include <log/platform/platform.h>

#if LOG_SHARED
#include <log/detail/logger_shmem.h>
#endif /*LOG_SHARED*/

#if LOG_USE_SYSTEMINFO
#include <log/detail/logger_sysinfo.h>
#endif /*LOG_USE_SYSTEMINFO*/

#include <stdarg.h>
#include <stdio.h>

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace logging {
namespace detail {

class logger : public logger_interface {
 public:
  typedef void (*delete_fn_type)(logger_interface* ptr, void* user_param);

  /** delete_fn is called (instead of delete) when the reference count drops to zero. */
  logger(delete_fn_type delete_fn, void* delete_fn_user_param)
      : ref_counter_(0),
        delete_fn_(delete_fn),
        delete_fn_user_param_(delete_fn_user_param),
        is_master_(true),
        shared_page_(NULL),
        storage_(this),
        plugins_(this),
        dispatcher_(plugins_, dispatcher_options()),
        verbose_(logger_verbose_all),
        process_macro_in_log_text_(false),
        log_sys_info_(true),
        header_(std::make_shared<header_template>(kDefaultHeaderFormat)) {
#if LOG_SHARED
    is_master_ = false;
    if (shared_obj::try_find_shared_object(0) == NULL) {
      shared_page_ = shared_obj::create_shared_object(0, static_cast<logger_interface*>(this));
      is_master_ = shared_page_ != NULL;
    }
#endif /*LOG_SHARED*/

    reload_config();
  }

  ~logger() LOG_METHOD_OVERRIDE {
#if LOG_SHARED
    if (shared_page_) shared_obj::free_shared_object(0);
    shared_page_ = NULL;
#endif /*LOG_SHARED*/

    dispatcher_.stop();
    dispatcher_.close_outputs();
    plugins_.detach_all();
    storage_.clear();

    logger_interface* to = redirect_.exchange(NULL);
    if (to) {
      // the modules that registered these through us are gone with our last reference
      for (size_t i = 0; i < handed_factories_.size(); i++) to->unregister_plugin_factory(handed_factories_[i]);
      to->deref();
    }
  }

  unsigned int get_version() const LOG_METHOD_OVERRIDE { return 0x02010101; }

  /** Commands the core handles itself; plugins cannot claim these ids. */
  enum { kCmdHandOver = 0x1F01, kCmdHandOverDone = 0x1F02 };
  enum { kHandOverMagic = 0x4C4F4752 };

  /**
   * The owner keeps its records queued until the previous logger has written
   * the records it got before the hand over (kCmdHandOverDone), so the log
   * keeps the order. Bounded, a lost notification only delays the output.
   */
  void hold_output_for_hand_over() { dispatcher_.hold(std::chrono::seconds(2)); }
  void release_output_hold() { dispatcher_.release_hold(); }

  /** The new owner takes the shared page it was handed over. */
  void adopt_shared_page() {
#if LOG_SHARED
    shared_page_ = reinterpret_cast<void*>(shared_obj::try_find_shared_object_page(0));
    is_master_ = shared_page_ != NULL;
#endif /*LOG_SHARED*/
  }

  ///////////////////////////////// storage /////////////////////////////////

  bool set_storage_item(const char* key, uint64_t u64_value, int64_t i64_value, void* pv_value,
                        storage::free_fn_type free_fn) LOG_METHOD_OVERRIDE {
    if (logger_interface* to = redirect()) return to->set_storage_item(key, u64_value, i64_value, pv_value, free_fn);
    return storage_.set(key, u64_value, i64_value, pv_value, free_fn);
  }

  bool unset_storage_item(const char* key) LOG_METHOD_OVERRIDE {
    if (logger_interface* to = redirect()) return to->unset_storage_item(key);
    return storage_.unset(key);
  }

  bool read_storage_item(const char* key, uint64_t* u64_value, int64_t* i64_value,
                         void** pv_value) const LOG_METHOD_OVERRIDE {
    if (logger_interface* to = redirect()) return to->read_storage_item(key, u64_value, i64_value, pv_value);
    return storage_.read(key, u64_value, i64_value, pv_value);
  }

  ////////////////////////////// configuration //////////////////////////////

  void set_config_param(const char* key, const char* value) LOG_METHOD_OVERRIDE {
    if (logger_interface* to = redirect()) return to->set_config_param(key, value);
    if (!key) return;
    std::lock_guard<std::recursive_mutex> lock(config_mutex_);
    std::string expanded = process_config_macros_value(value ? value : "");
    std::string canonical_key, canonical_value;
    if (canonical_config_entry(key, expanded, canonical_key, canonical_value) && canonical_key != key) {
      config_.set_user(key, expanded);  // the alias stays readable with LOG_GET_CONFIG_PARAM
      config_.set_source(key, "code");
    }
    config_.set_user(canonical_key, canonical_value);
    config_.set_source(canonical_key, "code");
    update_config(config_.effective());
  }

  /** Copies the value of an exact key; returns 1 if it fit into the buffer. */
  int get_config_param(const char* key, char* buffer, int buffer_size) const LOG_METHOD_OVERRIDE {
    if (logger_interface* to = redirect()) return to->get_config_param(key, buffer, buffer_size);
    if (!buffer || buffer_size <= 0) return 0;
    *buffer = 0;

    std::string value;
    if (key) config_.get(key, value);
    if (buffer_size <= static_cast<int>(value.size()) + 1) return 0;
    memcpy(buffer, value.c_str(), value.size() + 1);
    return 1;
  }

  /** Expand $(...) config macros with the config macro plugins until nothing changes. */
  std::string process_config_macros_value(std::string val) const LOG_METHOD_OVERRIDE {
    if (logger_interface* to = redirect()) return to->process_config_macros_value(val);
    const int kMaxPasses = 16;  // a plugin that keeps reporting changes must not hang the logger

    std::vector<logging::shared_ptr<logger_config_macro_plugin_interface> > macro_plugins;
    plugins_.plugins_of(kLogPluginTypeConfigMacro, macro_plugins);

    for (int pass = 0; pass < kMaxPasses; pass++) {
      bool replaced = false;
      for (size_t i = 0; i < macro_plugins.size(); i++) replaced |= macro_plugins[i]->process(val);
      if (!replaced) break;
    }
    return val;
  }

  bool is_master() const LOG_METHOD_OVERRIDE { return is_master_; }

  /** Set once this instance handed its role over to another logger. */
  bool is_handed_over() const { return redirect() != NULL; }

  ///////////////////////////////// logging /////////////////////////////////

  void LOG_CDECL log(int verb_level, void* addr, const char* function_name, const char* source_file,
                     int line_number, const char* format, ...) LOG_METHOD_OVERRIDE {
    if (!redirect() && !is_enabled(verb_level)) return;

    va_list arguments;
    va_start(arguments, format);
    log_args(verb_level, addr, function_name, source_file, line_number, format, arguments);
    va_end(arguments);
  }

  void log_args(int verb_level, void* addr, const char* function_name, const char* source_file, int line_number,
                const char* format, va_list arguments) LOG_METHOD_OVERRIDE {
    if (logger_interface* to = redirect())
      return to->log_args(verb_level, addr, function_name, source_file, line_number, format, arguments);
    if (!is_enabled(verb_level)) return;

    std::shared_ptr<const header_template> header = current_header();
    bool expand_text = process_macro_in_log_text_ && header_template::has_tokens(format);

    record_context ctx;
    fill_context(ctx, verb_level, addr, function_name, source_file, line_number,
                 expand_text || header->uses_module());

    std::string text;
    if (expand_text)
      str::format_arguments_list(text, header_template::render(format, ctx).c_str(), arguments);
    else
      str::format_arguments_list(text, format ? format : "", arguments);

    emit(log_record(verb_level, header->render(ctx), text));
  }

  void log_cmd(int cmd_id, int verb_level, void* addr, const char* function_name, const char* source_file,
               int line_number, const void* vparam, int iparam) LOG_METHOD_OVERRIDE {
    if (cmd_id == kCmdHandOver) {
      if (iparam == kHandOverMagic) hand_over_to(static_cast<logger_interface*>(const_cast<void*>(vparam)));
      return;
    }
    if (cmd_id == kCmdHandOverDone) {
      if (iparam == kHandOverMagic) release_output_hold();
      return;
    }
    if (logger_interface* to = redirect())
      return to->log_cmd(cmd_id, verb_level, addr, function_name, source_file, line_number, vparam, iparam);

    plugin_registry::plugin_ptr plugin = plugins_.command(cmd_id);
    logger_command_plugin_interface* cmd = dynamic_cast<logger_command_plugin_interface*>(plugin.get());
    if (!cmd) return;

    std::string header = command_header(verb_level, addr, function_name, source_file, line_number);
    std::string result;
    if (cmd->cmd(result, cmd_id, verb_level, addr, vparam, iparam) && is_enabled(verb_level))
      emit(log_record(verb_level, header, result));
  }

  void log_cmd_args(int cmd_id, int verb_level, void* addr, const char* function_name, const char* source_file,
                    int line_number, const void* vparam, int iparam, va_list args) LOG_METHOD_OVERRIDE {
    if (logger_interface* to = redirect())
      return to->log_cmd_args(cmd_id, verb_level, addr, function_name, source_file, line_number, vparam, iparam,
                              args);

    plugin_registry::plugin_ptr plugin = plugins_.command(cmd_id);
    logger_args_command_plugin_interface* cmd = dynamic_cast<logger_args_command_plugin_interface*>(plugin.get());
    if (!cmd) return;

    std::string header = command_header(verb_level, addr, function_name, source_file, line_number);
    std::string result;
    if (cmd->cmd_args(result, cmd_id, verb_level, addr, vparam, iparam, args) && is_enabled(verb_level))
      emit(log_record(verb_level, header, result));
  }

  void LOG_CDECL log_cmd_vargs(int cmd_id, int verb_level, void* addr, const char* function_name,
                               const char* source_file, int line_number, const void* vparam, int iparam,
                               ...) LOG_METHOD_OVERRIDE {
    va_list args;
    va_start(args, iparam);
    log_cmd_args(cmd_id, verb_level, addr, function_name, source_file, line_number, vparam, iparam, args);
    va_end(args);
  }

  log_stream stream(int verb_level, void* addr, const char* function_name, const char* source_file,
                    int line_number) LOG_METHOD_OVERRIDE {
    return log_stream(this, verb_level, addr, function_name, source_file, line_number);
  }

  void flush(bool wait_ack) LOG_METHOD_OVERRIDE {
    if (logger_interface* to = redirect()) return to->flush(wait_ack);
    dispatcher_.flush(wait_ack);
  }

  void reload_config() LOG_METHOD_OVERRIDE {
    if (logger_interface* to = redirect()) return to->reload_config();
    std::lock_guard<std::recursive_mutex> lock(config_mutex_);
    cfg::KeyValueTypeList config = config_.effective();
    reload_from_config_plugins(config);
    update_config(config);
  }

  /** Writes the configuration, plugins and factories, regardless of the Verbose filter. */
  void dump_state(int verb_level) LOG_METHOD_OVERRIDE {
    if (logger_interface* to = redirect()) return to->dump_state(verb_level);
    emit(log_record(verb_level, std::string(), "*** Logger actual config ***"));
    cfg::KeyValueTypeList config = config_.effective();
    for (cfg::KeyValueTypeList::const_iterator it = config.begin(); it != config.end(); ++it) {
      std::string source = config_.source(it->first);
      std::string line = it->first + " = " + it->second;
      if (!source.empty()) line += "    [" + source + "]";
      if (!is_known_config_key(it->first)) line += "    (unknown key)";
      emit(log_record(verb_level, std::string(), line));
    }

    emit(log_record(verb_level, std::string(), "*** Logger loaded plugins ***"));
    std::vector<plugin_registry::plugin_ptr> plugins;
    plugins_.plugins(plugins);
    for (size_t i = 0; i < plugins.size(); i++) {
      char line[512];
      snprintf(line, sizeof(line), "Plugin Name: %s, Instance name: %s, Plugin Type: %d, Addr: %.8llX",
               safe(plugins[i]->type()), safe(plugins[i]->name()), plugins[i]->plugin_type(),
               static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(plugins[i].get())));
      emit(log_record(verb_level, std::string(), line));
    }

    emit(log_record(verb_level, std::string(), "*** Logger plugins factories ***"));
    std::vector<logger_plugin_factory_interface*> factories;
    plugins_.factories(factories);
    for (size_t i = 0; i < factories.size(); i++) {
      char line[512];
      snprintf(line, sizeof(line), "Plugin Name: %s, Plugin Type: %d", safe(factories[i]->type()),
               factories[i]->plugin_type());
      emit(log_record(verb_level, std::string(), line));
    }

    emit(log_record(verb_level, std::string(), "*** Logger status ends ***"));
  }

  ///////////////////////////////// plugins /////////////////////////////////

  bool register_plugin_factory(logger_plugin_factory_interface* factory) LOG_METHOD_OVERRIDE {
    if (logger_interface* to = redirect()) return to->register_plugin_factory(factory);
    return plugins_.register_factory(factory);
  }

  bool unregister_plugin_factory(logger_plugin_factory_interface* factory) LOG_METHOD_OVERRIDE {
    if (logger_interface* to = redirect()) return to->unregister_plugin_factory(factory);
    return plugins_.unregister_factory(factory);
  }

  void get_registered_plugin_factories(
      std::vector<logger_plugin_factory_interface*>& factories) const LOG_METHOD_OVERRIDE {
    if (logger_interface* to = redirect()) return to->get_registered_plugin_factories(factories);
    plugins_.factories(factories);
  }

  /** Takes ownership of the plugin; the attached plugin receives the current configuration. */
  bool attach_plugin(logger_plugin_interface* plugin) LOG_METHOD_OVERRIDE {
    if (logger_interface* to = redirect()) return to->attach_plugin(plugin);
    if (!plugins_.attach(plugin)) return false;
    record_dispatcher::outputs_lock hold(dispatcher_);
    plugin->config_updated(config_.effective());
    return true;
  }

  bool detach_plugin(logger_plugin_interface* plugin) LOG_METHOD_OVERRIDE {
    if (logger_interface* to = redirect()) return to->detach_plugin(plugin);
    return plugins_.detach(plugin);
  }

  ///////////////////////////// reference count /////////////////////////////

  int ref() LOG_METHOD_OVERRIDE { return ++ref_counter_; }

  int deref() LOG_METHOD_OVERRIDE {
    int refs = --ref_counter_;
    if (refs <= 0 && delete_fn_) delete_fn_(this, delete_fn_user_param_);
    return refs;
  }

  int ref_counter() const LOG_METHOD_OVERRIDE { return ref_counter_; }

 private:
  static const char* safe(const char* s) { return s ? s : ""; }

  logger_interface* redirect() const { return redirect_.load(std::memory_order_acquire); }

  /**
   * Hand the role of the shared logger over to the owner module's logger:
   * the configuration set from code and the factories it lacks move to it,
   * the shared page points to it, own outputs are closed and from now on
   * every call is forwarded. Plugins attached by hand stay here and are
   * released, their ownership cannot cross module heaps.
   */
  void hand_over_to(logger_interface* target) {
    if (!target || target == this || redirect()) return;
    std::lock_guard<std::recursive_mutex> lock(config_mutex_);

    cfg::KeyValueTypeList user = config_.user();
    for (cfg::KeyValueTypeList::const_iterator it = user.begin(); it != user.end(); ++it)
      target->set_config_param(it->first.c_str(), it->second.c_str());

    std::vector<logger_plugin_factory_interface*> theirs;
    target->get_registered_plugin_factories(theirs);
    std::vector<logger_plugin_factory_interface*> ours;
    plugins_.factories(ours);
    for (size_t i = 0; i < ours.size(); i++) {
      bool type_known = false;
      for (size_t k = 0; k < theirs.size() && !type_known; k++)
        type_known = strcmp(safe(theirs[k]->type()), safe(ours[i]->type())) == 0;
      if (!type_known && target->register_plugin_factory(ours[i])) handed_factories_.push_back(ours[i]);
    }
    if (!handed_factories_.empty()) target->reload_config();  // load what waited for these factories

    target->ref();
    redirect_.store(target, std::memory_order_release);
#if LOG_SHARED
    if (shared_obj::try_find_shared_object(0) == static_cast<logger_interface*>(this))
      shared_obj::publish_shared_object(0, target);
    shared_page_ = NULL;  // the new owner frees it
#endif /*LOG_SHARED*/
    is_master_ = false;

    // A hand over may run under the Windows loader lock, so nothing here waits
    // for the writer thread: it closes our outputs after the queued records.
    dispatcher_.after_queue([this, target] { release_after_hand_over(target); });
  }

  void release_after_hand_over(logger_interface* target) {
    dispatcher_.flush(true);
    dispatcher_.close_outputs();
    plugins_.detach_all();

    // factories owned by our plugins went away with them
    std::vector<logger_plugin_factory_interface*> ours;
    plugins_.factories(ours);
    std::vector<logger_plugin_factory_interface*> kept;
    for (size_t i = 0; i < handed_factories_.size(); i++) {
      bool alive = false;
      for (size_t k = 0; k < ours.size() && !alive; k++) alive = ours[k] == handed_factories_[i];
      if (alive)
        kept.push_back(handed_factories_[i]);
      else
        target->unregister_plugin_factory(handed_factories_[i]);
    }
    handed_factories_.swap(kept);

    target->log_cmd(kCmdHandOverDone, logger_verbose_mute, NULL, NULL, NULL, 0, NULL, kHandOverMagic);
  }

  static record_dispatcher::options dispatcher_options() {
    record_dispatcher::options opts;
    opts.asynchronous = LOG_MULTITHREADED != 0;
    opts.max_queued = LOG_MULTITHREADED_MAX_BUFFERED_MESSAGES;
    opts.block_on_overflow = LOG_MULTITHREADED_STOP_CALLER_ON_OVERFLOW != 0;
    return opts;
  }

  bool is_enabled(int verb_level) const { return (verbose_ & verb_level) != 0; }

  std::shared_ptr<const header_template> current_header() const {
    std::lock_guard<std::mutex> lock(header_mutex_);
    return header_;
  }

  void fill_context(record_context& ctx, int verb_level, void* addr, const char* function_name,
                    const char* source_file, int line_number, bool need_module) {
    ctx.verb_level = verb_level;
    ctx.function_name = function_name;
    ctx.source_file = source_file;
    ctx.line_number = line_number;
    platform::local_time(ctx.time, ctx.millisec);
    ctx.process_id = platform::process_id();
    ctx.thread_id = platform::thread_id();
    if (need_module && LOG_USE_MODULEDEFINITION) ctx.module_path = modules_.module_path(addr);
  }

  std::string command_header(int verb_level, void* addr, const char* function_name, const char* source_file,
                             int line_number) {
    if (!is_enabled(verb_level)) return std::string();
    std::shared_ptr<const header_template> header = current_header();
    record_context ctx;
    fill_context(ctx, verb_level, addr, function_name, source_file, line_number, header->uses_module());
    return header->render(ctx);
  }

  /** The session opens with an empty record and, if enabled, the system information. */
  void emit(const log_record& record) {
    std::call_once(session_started_, [this] {
      dispatcher_.write(log_record(logger_verbose_all, std::string(), std::string()));
#if LOG_USE_SYSTEMINFO
      if (log_sys_info_) dispatcher_.write(log_record(logger_verbose_all, std::string(), query_system_info()));
#endif /*LOG_USE_SYSTEMINFO*/
    });
    dispatcher_.write(record);
  }

  void apply(const logger_settings& settings) {
    verbose_ = settings.verbose;
    process_macro_in_log_text_ = settings.process_macro_in_log_text;
    log_sys_info_ = settings.log_sys_info;

    std::lock_guard<std::mutex> lock(header_mutex_);
    if (header_->format() != settings.header_format)
      header_ = std::make_shared<header_template>(settings.header_format);
  }

  /** Config plugins in load order, then the environment; records where each value came from. */
  void reload_from_config_plugins(cfg::KeyValueTypeList& config) {
    std::vector<logging::shared_ptr<logger_config_plugin_interface> > config_plugins;
    plugins_.plugins_of(kLogPluginTypeConfig, config_plugins);
    for (size_t i = 0; i < config_plugins.size(); i++) {
      cfg::KeyValueTypeList before = config;
      config_plugins[i]->reload(config);
      note_sources(before, config, safe(config_plugins[i]->type()));
    }

    std::string env_text;
    const char* env_name = LOG_CONFIG_ENV;
    if (*env_name && platform::environment_variable(env_name, env_text)) {
      cfg::KeyValueTypeList before = config;
      cfg::KeyValueTypeList env;
      parse_config_assignments(env_text, env);
      for (cfg::KeyValueTypeList::iterator it = env.begin(); it != env.end(); ++it)
        cfg::set_value(config, it->first, process_config_macros_value(it->second));
      note_sources(before, config, "env");
    }
    canonicalize_config(config);
  }

  void note_sources(const cfg::KeyValueTypeList& before, const cfg::KeyValueTypeList& after, const char* source) {
    for (cfg::KeyValueTypeList::const_iterator it = after.begin(); it != after.end(); ++it) {
      bool found = false;
      const std::string& old_value = cfg::get_value(before, it->first, std::string(), &found);
      if (!found || old_value != it->second) {
        config_.set_source(it->first, source);
        std::string key, value;
        if (canonical_config_entry(it->first, it->second, key, value)) config_.set_source(key, source);
      }
    }
  }

  /** Reports keys the logger and its builtin plugins never read, once per key. */
  void report_unknown_keys(const cfg::KeyValueTypeList& config) {
    for (cfg::KeyValueTypeList::const_iterator it = config.begin(); it != config.end(); ++it) {
      if (is_known_config_key(it->first) || !config_.mark_reported(it->first)) continue;
      std::string text = "crosslogger: unknown config key '" + it->first + "' (" +
                         (config_.source(it->first).empty() ? std::string("code") : config_.source(it->first)) +
                         ")\n";
      platform::debug_output(text.c_str());
    }
  }

  /**
   * Merge user values over the given configuration, expand macros, apply it and
   * load the plugins it asks for. Newly loaded plugins (a config plugin, a macro
   * plugin) may change the configuration, so this repeats until nothing new loads.
   * config_mutex_ must be held.
   */
  void update_config(cfg::KeyValueTypeList config) {
    const int kMaxLoadPasses = 16;  // each pass must load something new; a cycle must not hang the logger
    for (int pass = 0; pass < kMaxLoadPasses; pass++) {
      cfg::KeyValueTypeList user = config_.user();
      for (cfg::KeyValueTypeList::iterator it = user.begin(); it != user.end(); ++it) {
        it->second = process_config_macros_value(it->second);
        cfg::set_value(config, it->first, it->second);
        config_.set_source(it->first, "code");
      }
      config_.set_user_list(user);

      for (cfg::KeyValueTypeList::iterator it = config.begin(); it != config.end(); ++it)
        it->second = process_config_macros_value(it->second);

      config_.set_effective(config);
      logger_settings settings = logger_settings::decode(config);
      apply(settings);

      std::vector<plugin_request> requests = requested_plugins(settings.load_plugins_from_config ? config : user);
      std::vector<plugin_registry::plugin_ptr> loaded;
      for (size_t i = 0; i < requests.size(); i++) {
        plugin_registry::plugin_ptr plugin = plugins_.create_and_attach(requests[i].first, requests[i].second);
        if (plugin) loaded.push_back(plugin);
      }
      if (loaded.empty()) break;

      {
        record_dispatcher::outputs_lock hold(dispatcher_);
        for (size_t i = 0; i < loaded.size(); i++) loaded[i]->config_updated(config);
      }
      reload_from_config_plugins(config);
    }

    std::vector<plugin_registry::plugin_ptr> all;
    plugins_.plugins(all);
    {
      record_dispatcher::outputs_lock hold(dispatcher_);
      for (size_t i = 0; i < all.size(); i++) all[i]->config_updated(config);
    }
    report_unknown_keys(config);
  }

  std::atomic<int> ref_counter_;
  delete_fn_type delete_fn_;
  void* delete_fn_user_param_;

  bool is_master_;
  void* shared_page_;

  // declaration order is destruction order in reverse: outputs go before storage
  storage storage_;
  plugin_registry plugins_;
  record_dispatcher dispatcher_;
  module_resolver modules_;

  config_store config_;
  std::recursive_mutex config_mutex_;  // serializes configuration updates

  std::atomic<int> verbose_;
  std::atomic<bool> process_macro_in_log_text_;
  std::atomic<bool> log_sys_info_;
  std::shared_ptr<const header_template> header_;
  mutable std::mutex header_mutex_;

  std::once_flag session_started_;

  std::atomic<logger_interface*> redirect_{NULL};                // the owner's logger after a hand over
  std::vector<logger_plugin_factory_interface*> handed_factories_;  // registered in it by us
};

#if LOG_SHARED
/** Logger published by another module in the shared page, NULL if none. */
inline logger_interface* find_shared_logger() {
  return static_cast<logger_interface*>(shared_obj::try_find_shared_object(0));
}
#endif /*LOG_SHARED*/

}  // namespace detail
}  // namespace logging

#endif /*LOGGER_CORE_LOGGER_HEADER*/
