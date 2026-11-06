// Plugin factories and attached plugin instances of one logger.
//
// Ownership: an attached plugin is owned by the registry (logging::shared_ptr);
// factories are owned by whoever registered them. Unregistering a factory
// detaches every plugin it created, because the factory's code may be about to
// be unloaded together with its module.
//
// Locking: structural changes (attach, detach, factory changes) are serialized by
// a recursive mutex, so plugin attach()/detach() callbacks may attach, detach
// and register other plugins. Readers (record writing, commands) only take the
// short data lock and work on snapshots, so they never wait for a plugin callback.
#ifndef LOGGER_CORE_PLUGIN_REGISTRY_HEADER
#define LOGGER_CORE_PLUGIN_REGISTRY_HEADER

#include <log/logger_interfaces.h>

#include <string.h>

#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace logging {
namespace detail {

class plugin_registry {
 public:
  typedef logging::shared_ptr<logger_plugin_interface> plugin_ptr;
  typedef logging::shared_ptr<logger_output_plugin_interface> output_ptr;
  typedef std::vector<output_ptr> output_list;

  explicit plugin_registry(logger_interface* owner) : owner_(owner), version_(0) {}
  ~plugin_registry() { detach_all(); }

  /////////////////////////////// factories ///////////////////////////////

  bool register_factory(logger_plugin_factory_interface* factory) {
    if (!factory || !valid_type(factory->plugin_type())) return false;

    std::lock_guard<std::mutex> lock(data_mutex_);
    for (size_t i = 0; i < factories_.size(); i++)
      if (factories_[i] == factory) return false;
    factories_.push_back(factory);
    return true;
  }

  bool unregister_factory(logger_plugin_factory_interface* factory) {
    if (!factory) return false;
    std::lock_guard<std::recursive_mutex> change(change_mutex_);

    bool found = false;
    std::vector<plugin_ptr> created;
    {
      std::lock_guard<std::mutex> lock(data_mutex_);
      for (size_t i = 0; i < factories_.size(); i++) {
        if (factories_[i] != factory) continue;
        factories_.erase(factories_.begin() + i);
        found = true;
        break;
      }
      for (size_t i = 0; i < entries_.size(); i++)
        if (entries_[i].factory == factory) created.push_back(entries_[i].plugin);
    }

    for (size_t i = created.size(); i > 0; i--) detach(created[i - 1].get());
    return found;
  }

  void factories(std::vector<logger_plugin_factory_interface*>& out) const {
    std::lock_guard<std::mutex> lock(data_mutex_);
    out = factories_;
  }

  //////////////////////////////// plugins ////////////////////////////////

  /**
   * Attach a plugin given by raw pointer and take its ownership.
   * A plugin that is already attached stays as is and false is returned; a
   * plugin that refuses to attach is deleted.
   */
  bool attach(logger_plugin_interface* plugin) {
    if (!plugin) return false;
    std::lock_guard<std::recursive_mutex> change(change_mutex_);
    if (is_attached(plugin)) return false;
    return attach(plugin_ptr(plugin), NULL, std::string());
  }

  /** Create a plugin by factory type name and attach it. Empty if impossible. */
  plugin_ptr create_and_attach(const std::string& type, const std::string& name) {
    std::lock_guard<std::recursive_mutex> change(change_mutex_);
    if (is_attached(type.c_str(), name.c_str())) return plugin_ptr();

    logger_plugin_factory_interface* factory = NULL;
    {
      std::lock_guard<std::mutex> lock(data_mutex_);
      for (size_t i = 0; i < factories_.size() && !factory; i++)
        if (type == safe(factories_[i]->type())) factory = factories_[i];
    }
    if (!factory) return plugin_ptr();

    plugin_ptr plugin = factory->create(name.c_str());
    if (!plugin || !attach(plugin, factory, type)) return plugin_ptr();
    return plugin;
  }

  bool detach(const logger_plugin_interface* plugin) {
    if (!plugin) return false;
    std::lock_guard<std::recursive_mutex> change(change_mutex_);

    plugin_ptr removed;
    {
      std::lock_guard<std::mutex> lock(data_mutex_);
      for (size_t i = 0; i < entries_.size(); i++) {
        if (entries_[i].plugin.get() != plugin) continue;
        removed = entries_[i].plugin;
        entries_.erase(entries_.begin() + i);
        changed();
        break;
      }
    }
    if (!removed) return false;

    removed->detach(owner_);
    return true;
  }

  /** Detach every plugin, the most recently attached first. */
  void detach_all() {
    std::lock_guard<std::recursive_mutex> change(change_mutex_);
    while (true) {
      plugin_ptr last;
      {
        std::lock_guard<std::mutex> lock(data_mutex_);
        if (entries_.empty()) break;
        last = entries_.back().plugin;
      }
      detach(last.get());
    }
  }

  /** Matches the plugin's own type or the factory type it was created by. */
  bool is_attached(const char* type, const char* name) const {
    std::lock_guard<std::mutex> lock(data_mutex_);
    for (size_t i = 0; i < entries_.size(); i++) {
      const logger_plugin_interface* p = entries_[i].plugin.get();
      if (type && strcmp(safe(p->type()), type) != 0 && entries_[i].factory_type != type) continue;
      if (name && strcmp(safe(p->name()), name) != 0) continue;
      return true;
    }
    return false;
  }

  /** All plugins, grouped by plugin type, in attach order within a type. */
  void plugins(std::vector<plugin_ptr>& out) const {
    out.clear();
    std::lock_guard<std::mutex> lock(data_mutex_);
    for (int type = kLogPluginTypeMin; type <= kLogPluginTypeMax; type++)
      for (size_t i = 0; i < entries_.size(); i++)
        if (entries_[i].type == type) out.push_back(entries_[i].plugin);
  }

  template <typename TPlugin>
  void plugins_of(int plugin_type, std::vector<logging::shared_ptr<TPlugin> >& out) const {
    out.clear();
    std::lock_guard<std::mutex> lock(data_mutex_);
    for (size_t i = 0; i < entries_.size(); i++) {
      if (entries_[i].type != plugin_type) continue;
      logging::shared_ptr<TPlugin> p = logging::dynamic_pointer_cast<TPlugin>(entries_[i].plugin);
      if (p) out.push_back(p);
    }
  }

  /** Output plugins; the list is rebuilt only after a change. */
  std::shared_ptr<const output_list> outputs() const {
    std::lock_guard<std::mutex> lock(data_mutex_);
    if (!outputs_) {
      std::shared_ptr<output_list> list = std::make_shared<output_list>();
      for (size_t i = 0; i < entries_.size(); i++) {
        if (entries_[i].type != kLogPluginTypeOutput) continue;
        output_ptr p = logging::dynamic_pointer_cast<logger_output_plugin_interface>(entries_[i].plugin);
        if (p) list->push_back(p);
      }
      outputs_ = list;
    }
    return outputs_;
  }

  /** Plugin serving a command id; the first attached plugin claiming it wins. */
  plugin_ptr command(int cmd_id) const {
    std::lock_guard<std::mutex> lock(data_mutex_);
    if (!commands_valid_) rebuild_commands();
    std::map<int, plugin_ptr>::const_iterator it = commands_.find(cmd_id);
    return it == commands_.end() ? plugin_ptr() : it->second;
  }

  /** Changes on every attach/detach. */
  unsigned int version() const {
    std::lock_guard<std::mutex> lock(data_mutex_);
    return version_;
  }

 private:
  struct entry {
    plugin_ptr plugin;
    logger_plugin_factory_interface* factory;  // NULL if attached by the user
    std::string factory_type;                  // type name it was created by
    int type;
  };

  static bool valid_type(int type) { return type >= kLogPluginTypeMin && type <= kLogPluginTypeMax; }
  static const char* safe(const char* s) { return s ? s : ""; }

  bool is_attached(const logger_plugin_interface* plugin) const {
    std::lock_guard<std::mutex> lock(data_mutex_);
    for (size_t i = 0; i < entries_.size(); i++)
      if (entries_[i].plugin.get() == plugin) return true;
    return false;
  }

  /** change_mutex_ must be held. */
  bool attach(const plugin_ptr& plugin, logger_plugin_factory_interface* factory, const std::string& factory_type) {
    int type = plugin->plugin_type();
    if (!valid_type(type)) return false;
    if (!plugin->attach(owner_)) return false;

    entry e;
    e.plugin = plugin;
    e.factory = factory;
    e.factory_type = factory_type;
    e.type = type;

    std::lock_guard<std::mutex> lock(data_mutex_);
    entries_.push_back(e);
    changed();
    return true;
  }

  /** data_mutex_ must be held. */
  void changed() {
    ++version_;
    outputs_.reset();
    commands_valid_ = false;
  }

  /** data_mutex_ must be held. */
  void rebuild_commands() const {
    const int kMaxCmdsPerPlugin = 32;
    commands_.clear();
    for (size_t i = 0; i < entries_.size(); i++) {
      int cmd_ids[kMaxCmdsPerPlugin];
      memset(cmd_ids, 0, sizeof(cmd_ids));

      const plugin_ptr& p = entries_[i].plugin;
      if (entries_[i].type == kLogPluginTypeCommand) {
        logger_command_plugin_interface* cmd = dynamic_cast<logger_command_plugin_interface*>(p.get());
        if (cmd) cmd->get_cmd_ids(cmd_ids, kMaxCmdsPerPlugin);
      } else if (entries_[i].type == kLogPluginTypeArgsCommand) {
        logger_args_command_plugin_interface* cmd = dynamic_cast<logger_args_command_plugin_interface*>(p.get());
        if (cmd) cmd->get_cmd_ids(cmd_ids, kMaxCmdsPerPlugin);
      } else {
        continue;
      }

      for (int k = 0; k < kMaxCmdsPerPlugin; k++)
        if (cmd_ids[k] && commands_.find(cmd_ids[k]) == commands_.end()) commands_[cmd_ids[k]] = p;
    }
    commands_valid_ = true;
  }

  logger_interface* owner_;
  std::vector<entry> entries_;
  std::vector<logger_plugin_factory_interface*> factories_;
  unsigned int version_;

  mutable std::shared_ptr<const output_list> outputs_;
  mutable std::map<int, plugin_ptr> commands_;
  mutable bool commands_valid_ = false;

  mutable std::mutex data_mutex_;
  std::recursive_mutex change_mutex_;
};

}  // namespace detail
}  // namespace logging

#endif /*LOGGER_CORE_PLUGIN_REGISTRY_HEADER*/
