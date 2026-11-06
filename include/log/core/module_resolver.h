// Caller address -> binary name for the $(module)/$(MODULE) header tokens.
// The module list is cached and rescanned when an address falls outside every
// known module (a library loaded after the last scan).
#ifndef LOGGER_CORE_MODULE_RESOLVER_HEADER
#define LOGGER_CORE_MODULE_RESOLVER_HEADER

#include <log/platform/platform.h>

#include <list>
#include <mutex>
#include <string>
#include <vector>

namespace logging {
namespace detail {

class module_resolver {
 public:
  /** Full path of the binary that contains the address, empty if unknown. */
  std::string module_path(const void* address) {
    if (!address) return std::string();
    intptr_t addr = reinterpret_cast<intptr_t>(address);

    std::lock_guard<std::mutex> lock(mutex_);
    const std::string* cached = find(addr);
    if (cached) return *cached;

    rescan();
    cached = find(addr);
    if (cached) return *cached;

    // not in the module list (unusual loaders), ask the system directly
    module_entry_t module;
    if (!platform::query_module(address, module)) return std::string();
    if (module.size) add(module);
    return module.image_name;
  }

  void clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    modules_.clear();
  }

 private:
  struct range {
    intptr_t begin;
    intptr_t end;
    std::string path;
  };

  const std::string* find(intptr_t addr) const {
    for (size_t i = 0; i < modules_.size(); i++)
      if (addr >= modules_[i].begin && addr < modules_[i].end) return &modules_[i].path;
    return NULL;
  }

  void add(const module_entry_t& module) {
    range r;
    r.begin = module.base_address;
    r.end = module.base_address + static_cast<intptr_t>(module.size);
    r.path = module.image_name.empty() ? module.module_name : module.image_name;
    modules_.push_back(r);
  }

  void rescan() {
    std::list<module_entry_t> modules;
    if (!platform::query_modules(modules)) return;
    modules_.clear();
    for (std::list<module_entry_t>::const_iterator it = modules.begin(); it != modules.end(); ++it)
      if (it->size) add(*it);
  }

  std::vector<range> modules_;
  std::mutex mutex_;
};

}  // namespace detail
}  // namespace logging

#endif /*LOGGER_CORE_MODULE_RESOLVER_HEADER*/
