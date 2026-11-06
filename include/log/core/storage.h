// Named values plugins keep in the logger (logger_interface::set_storage_item and friends).
// An item may own a resource: its free function runs when the item is replaced,
// removed or the logger is destroyed.
#ifndef LOGGER_CORE_STORAGE_HEADER
#define LOGGER_CORE_STORAGE_HEADER

#include <log/logger_interfaces.h>

#include <list>
#include <mutex>
#include <string>

namespace logging {
namespace detail {

class storage {
 public:
  typedef void (*free_fn_type)(logger_interface* logger, const char* key, uint64_t u64_value, int64_t i64_value,
                               void* pv_value);

  explicit storage(logger_interface* owner) : owner_(owner) {}
  ~storage() { clear(); }

  /** \return true if the key is new, false if an existing item was replaced */
  bool set(const char* key, uint64_t u64_value, int64_t i64_value, void* pv_value, free_fn_type free_fn) {
    if (!key) return false;

    item replaced;
    bool is_new = true;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      item* existing = find(key);
      if (existing) {
        replaced = *existing;
        is_new = false;
      } else {
        items_.push_back(item());
        existing = &items_.back();
        existing->key = key;
      }
      existing->u64_value = u64_value;
      existing->i64_value = i64_value;
      existing->pv_value = pv_value;
      existing->free_fn = free_fn;
    }

    if (!is_new) release(replaced);
    return is_new;
  }

  bool unset(const char* key) {
    if (!key) return false;

    item removed;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      std::list<item>::iterator it = items_.begin();
      while (it != items_.end() && it->key != key) ++it;
      if (it == items_.end()) return false;
      removed = *it;
      items_.erase(it);
    }
    release(removed);
    return true;
  }

  bool read(const char* key, uint64_t* u64_value, int64_t* i64_value, void** pv_value) const {
    if (!key) return false;

    std::lock_guard<std::mutex> lock(mutex_);
    const item* found = const_cast<storage*>(this)->find(key);
    if (!found) return false;
    if (u64_value) *u64_value = found->u64_value;
    if (i64_value) *i64_value = found->i64_value;
    if (pv_value) *pv_value = found->pv_value;
    return true;
  }

  /** Release every item, newest first. */
  void clear() {
    std::list<item> items;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      items.swap(items_);
    }
    while (!items.empty()) {
      release(items.back());
      items.pop_back();
    }
  }

 private:
  struct item {
    std::string key;
    uint64_t u64_value;
    int64_t i64_value;
    void* pv_value;
    free_fn_type free_fn;

    item() : u64_value(0), i64_value(0), pv_value(NULL), free_fn(NULL) {}
  };

  item* find(const char* key) {
    for (std::list<item>::iterator it = items_.begin(); it != items_.end(); ++it)
      if (it->key == key) return &*it;
    return NULL;
  }

  /** Free functions run without the lock, they may use the storage themselves. */
  void release(const item& it) {
    if (it.free_fn) it.free_fn(owner_, it.key.c_str(), it.u64_value, it.i64_value, it.pv_value);
  }

  logger_interface* owner_;
  std::list<item> items_;
  mutable std::mutex mutex_;
};

}  // namespace detail
}  // namespace logging

#endif /*LOGGER_CORE_STORAGE_HEADER*/
