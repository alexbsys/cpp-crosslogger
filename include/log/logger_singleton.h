// Logger public declaration part
// This file must be included from C++
//
// Every module (exe, dll, so) that defines the logger owns one singleton: the
// access point the LOG_* macros go through.
//
// Life of a module's logger:
//   empty      nothing logged yet; the first get() creates the logger, or uses
//              the shared one of another module (LOG_SHARED)
//   live       get() returns it
//   shut down  after release() (LOG_SHUTDOWN): get() returns the null logger,
//              calls are accepted and ignored; reset() makes it empty again
//
// The logger is reference counted and deletes itself when the last reference
// goes; the singleton holds one reference.


#ifndef LOGGER_SINGLETON_HEADER
#define LOGGER_SINGLETON_HEADER

#include "logger_config.h"
#include "logger_interfaces.h"
#include <log/core/null_logger.h>
#include <log/detail/logger_utils.h>
#include <log/platform/platform.h>

#include <atomic>
#include <thread>

namespace logging {

/** Object a shut down singleton hands out instead of NULL. */
template <typename _TIf>
inline _TIf* null_object() { return NULL; }

template <>
inline logger_interface* null_object<logger_interface>() { return detail::null_logger::instance(); }

/** Selects the constant-initialized singleton constructor. */
struct lazy_singleton_tag {};

/// Singleton template implementation
template <typename _TIf, typename _TImpl = _TIf>
class singleton : public logger_singleton_interface<_TIf> {
 public:
  typedef _TIf* (*find_shared_fn_type)();

  singleton(void (*on_create_fn)(_TIf*) = NULL,
            int (_TIf::*ref_fn)() = NULL,
            int (_TIf::*deref_fn)() = NULL,
            int (_TIf::*ref_cnt_fn)() const = NULL,
            _TIf* ptr = NULL,
            bool need_delete = false)
      : ptr_(NULL),
        state_(kEmpty),
        created_here_(false),
        need_delete_(false),
        on_create_fn_(on_create_fn),
        find_shared_fn_(NULL),
        ref_fn_(ref_fn),
        deref_fn_(deref_fn),
        ref_cnt_fn_(ref_cnt_fn) {
    if (ptr) reset(ptr, need_delete);
  }

  /**
   * Constant-initialized form used by DEFINE_LOGGER: usable before any dynamic
   * initialization of the module, so static constructors may log.
   * find_shared_fn (may be NULL) is asked for another module's logger before
   * a new one is created.
   */
  constexpr singleton(lazy_singleton_tag, void (*on_create_fn)(_TIf*), find_shared_fn_type find_shared_fn)
      : ptr_(NULL),
        state_(kEmpty),
        created_here_(false),
        need_delete_(false),
        on_create_fn_(on_create_fn),
        find_shared_fn_(find_shared_fn),
        ref_fn_(&_TIf::ref),
        deref_fn_(&_TIf::deref),
        ref_cnt_fn_(&_TIf::ref_counter) {}

  ~singleton() { release(); }

  LOG_INLINE _TIf* operator->() { return get(); }

  /** Called by the logger when its last reference goes. */
  static void delete_fn(_TIf* obj, void* user_param) {
    (void)user_param;
    delete obj;
  }

  _TIf* get() {
    _TIf* p = ptr_.load(std::memory_order_acquire);
    return p ? p : get_slow();
  }

  /** Replace the instance (NULL: back to empty, the next get() creates one). Not final. */
  void reset(_TIf* ptr, bool need_delete = true) {
    if (ptr) add_ref(ptr);
    _TIf* old = ptr_.exchange(ptr);
    bool old_need_delete = need_delete_;
    need_delete_ = need_delete;
    created_here_.store(false);
    state_.store(ptr ? kLive : kEmpty);
    drop(old, old_need_delete);
  }

  /**
   * LOG_SHUTDOWN: drop the reference; from now on get() returns the null object.
   * Calls made after it are safe; a call running in another thread at the very
   * moment of the shutdown is not, stop the logging threads first.
   */
  void release() {
    state_.store(kShutDown);
    _TIf* old = ptr_.exchange(null_object<_TIf>());
    drop(old, need_delete_);
    need_delete_ = false;
  }

  /**
   * Module teardown at process exit: flush and stop handing the logger out,
   * but keep it alive. Other threads, and modules torn down later, may still
   * hold the pointer, and the process is ending anyway.
   */
  void retire() {
    state_.store(kShutDown);
    _TIf* old = ptr_.exchange(null_object<_TIf>());
    if (old && old != null_object<_TIf>()) old->flush(true);
  }

  bool is_shut_down() const { return state_.load() == kShutDown; }

  /** Whether the current instance was created by this singleton (not taken from another module). */
  bool created_here() const { return created_here_.load(); }

  /** Current instance without creating one; NULL if none. */
  _TIf* peek() const {
    _TIf* p = ptr_.load(std::memory_order_acquire);
    return p == null_object<_TIf>() ? NULL : p;
  }

  /** A new instance of this module with one reference held by the caller; on_create_fn has run. */
  _TIf* make_instance() {
    _TIf* p = new _TImpl(&delete_fn, this);
    add_ref(p);
    if (on_create_fn_) on_create_fn_(p);
    return p;
  }

  /** Use the given instance, created by make_instance(); takes over the caller's reference. */
  void adopt(_TIf* p) {
    _TIf* old = ptr_.exchange(p);
    state_.store(kLive);
    created_here_.store(true);
    drop(old, need_delete_);
    need_delete_ = false;
  }

 private:
  enum { kEmpty, kCreating, kLive, kShutDown };

  _TIf* get_slow() {
    while (true) {
      int state = state_.load();
      if (state == kLive || state == kShutDown) {
        _TIf* p = ptr_.load(std::memory_order_acquire);
        if (p) return p;
        if (state == kShutDown) return null_object<_TIf>();
      } else if (state == kEmpty && state_.compare_exchange_strong(state, kCreating)) {
        return create();
      }
      std::this_thread::yield();  // another thread is creating the logger
    }
  }

  _TIf* create() {
    bool created = false;
    _TIf* p = find_shared_fn_ ? find_shared_fn_() : NULL;
    if (p) {
      add_ref(p);
    } else {
      p = new _TImpl(&delete_fn, this);
      add_ref(p);
      created = true;
    }

    need_delete_ = false;
    created_here_.store(created);
    ptr_.store(p, std::memory_order_release);
    int expected = kCreating;
    if (!state_.compare_exchange_strong(expected, kLive)) {
      // shut down while creating
      _TIf* mine = ptr_.exchange(null_object<_TIf>());
      drop(mine, false);
      return null_object<_TIf>();
    }

    if (created && on_create_fn_) on_create_fn_(p);
    return p;
  }

  void add_ref(_TIf* p) {
    if (ref_fn_) (p->*ref_fn_)();
  }

  void drop(_TIf* p, bool need_delete) {
    if (!p || p == null_object<_TIf>()) return;
    int refs = deref_fn_ ? (p->*deref_fn_)() : 0;
    // only for instances given to reset() that have no delete function of their own
    if (refs <= 0 && need_delete && !deref_fn_) delete p;
  }

  std::atomic<_TIf*> ptr_;
  std::atomic<int> state_;
  std::atomic<bool> created_here_;
  bool need_delete_;

  void(*on_create_fn_)(_TIf*);
  find_shared_fn_type find_shared_fn_;
  int (_TIf::*ref_fn_)();
  int (_TIf::*deref_fn_)();
  int (_TIf::*ref_cnt_fn_)() const;
};

namespace detail {

/**
 * Static storage for a module's singleton: constant-initialized and never
 * destroyed, so the LOG_* macros work in any static constructor or destructor.
 */
template <typename _TIf, typename _TImpl>
union module_singleton_storage {
  singleton<_TIf, _TImpl> value;

  constexpr module_singleton_storage(void (*on_create_fn)(_TIf*), _TIf* (*find_shared_fn)())
      : value(lazy_singleton_tag(), on_create_fn, find_shared_fn) {}
  ~module_singleton_storage() {}
};

/**
 * Retires the module's logger when the module's statics are destroyed. At
 * process exit the logger is flushed and kept; when only this binary is
 * unloaded its reference is dropped, the code is about to go away.
 */
template <typename _TIf, typename _TImpl>
class module_holder {
 public:
  constexpr explicit module_holder(singleton<_TIf, _TImpl>* s) : singleton_(s) {}
  ~module_holder() {
    if (platform::module_teardown_is_process_exit(this_module_anchor()))
      singleton_->retire();
    else
      singleton_->release();
  }

 private:
  singleton<_TIf, _TImpl>* singleton_;
};

}  // namespace detail

}//namespace logging

#endif /*LOGGER_SINGLETON_HEADER*/
