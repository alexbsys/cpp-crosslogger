// Delivers formatted records to the output plugins.
//
// Synchronous mode writes on the calling thread. Asynchronous mode
// (LOG_MULTITHREADED) queues records for a writer thread; flush() waits until
// everything queued before the call has been written. Either way outputs are
// called by one thread at a time.
//
// A queue limit (LOG_MULTITHREADED_MAX_BUFFERED_MESSAGES, 0 = none) either
// blocks the callers (LOG_MULTITHREADED_STOP_CALLER_ON_OVERFLOW) or drops the
// oldest tenth of the queue and records the loss.
#ifndef LOGGER_CORE_RECORD_DISPATCHER_HEADER
#define LOGGER_CORE_RECORD_DISPATCHER_HEADER

#include <log/core/plugin_registry.h>
#include <log/detail/logger_strutils.h>
#include <log/platform/platform.h>
#include <log/logger_verbose.h>

#include <stdint.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace logging {
namespace detail {

struct log_record {
  int verb_level;
  std::string hdr;
  std::string text;

  log_record() : verb_level(logger_verbose_mute) {}
  log_record(int v, const std::string& h, const std::string& t) : verb_level(v), hdr(h), text(t) {}
};

class record_dispatcher {
 public:
  struct options {
    bool asynchronous;
    size_t max_queued;  // 0 = unlimited
    bool block_on_overflow;

    options() : asynchronous(false), max_queued(0), block_on_overflow(false) {}
  };

  record_dispatcher(const plugin_registry& registry, const options& opts)
      : registry_(registry), options_(opts), held_(false), stopping_(false), pushed_(0), written_(0), reconfiguring_depth_(0) {
    if (options_.asynchronous) {
      worker_ = std::thread(&record_dispatcher::run, this);
      worker_id_ = worker_.get_id();
    }
  }

  ~record_dispatcher() { stop(); }

  void write(const log_record& record) {
    if (!worker_.joinable()) {
      write_now(record);
      return;
    }

    std::unique_lock<std::mutex> lock(queue_mutex_);
    if (stopping_) {
      lock.unlock();
      write_now(record);
      return;
    }

    if (options_.max_queued && queue_.size() >= options_.max_queued) {
      if (options_.block_on_overflow && !on_worker_thread()) {
        space_.wait(lock, [this] { return queue_.size() < options_.max_queued || stopping_; });
      } else if (!options_.block_on_overflow) {
        size_t removed = queue_.size() / 10 + 1;
        queue_.erase(queue_.begin(), queue_.begin() + removed);
        queue_.push_back(log_record(
            logger_verbose_fatal, std::string(),
            str::stringformat("*** Log overflow. Removed %d log messages", static_cast<int>(removed))));
        ++pushed_;
      }
    }

    queue_.push_back(record);
    ++pushed_;
    lock.unlock();
    wake_.notify_one();
  }

  /**
   * Keeps records away from the outputs while the plugins are reconfigured;
   * plugins are not thread safe against their own write().
   */
  class outputs_lock {
   public:
    explicit outputs_lock(record_dispatcher& d) : d_(d), lock_(d.output_mutex_) {
      if (d_.reconfiguring_depth_++ == 0) d_.reconfiguring_thread_ = std::this_thread::get_id();
    }
    ~outputs_lock() {
      if (--d_.reconfiguring_depth_ == 0) d_.reconfiguring_thread_ = std::thread::id();
    }

   private:
    outputs_lock(const outputs_lock&);
    outputs_lock& operator=(const outputs_lock&);
    record_dispatcher& d_;
    std::unique_lock<std::recursive_mutex> lock_;
  };

  /** Wait until every record written before the call reached the outputs, then flush them. */
  void flush(bool wait_ack) {
    // waiting while holding outputs_lock would wait for the writer that waits for us
    bool holds_outputs = reconfiguring_depth_ > 0 && reconfiguring_thread_ == std::this_thread::get_id();
    if (worker_.joinable() && !on_worker_thread() && !holds_outputs) {
      std::unique_lock<std::mutex> lock(queue_mutex_);
      uint64_t target = pushed_;
      done_.wait(lock, [this, target] { return written_ >= target || stopping_; });
    }

    std::unique_lock<std::recursive_mutex> out(output_mutex_);
    std::shared_ptr<const plugin_registry::output_list> outputs = registry_.outputs();
    for (size_t i = 0; i < outputs->size(); i++) (*outputs)[i]->flush(wait_ack);
  }

  /**
   * Stop the writer thread after it has written the queue. Later records are
   * written synchronously. Safe at process exit on systems that kill the other
   * threads first: locks are taken with a timeout and leftovers are written here.
   */
  void stop() {
    if (!worker_.joinable()) return;

    std::unique_lock<std::mutex> lock(queue_mutex_, std::defer_lock);
    bool locked = lock_within(lock, exit_lock_timeout());
    stopping_ = true;
    if (locked) lock.unlock();
    wake_.notify_all();
    space_.notify_all();
    done_.notify_all();

    if (on_worker_thread())
      worker_.detach();
    else
      worker_.join();

    std::deque<log_record> rest;
    std::vector<std::function<void()> > tasks;
    if (lock_within(lock, exit_lock_timeout())) {
      rest.swap(queue_);
      tasks.swap(tasks_);
      lock.unlock();
    }
    for (size_t i = 0; i < rest.size(); i++) write_now(rest[i]);
    for (size_t i = 0; i < tasks.size(); i++) tasks[i]();
  }

  /**
   * Run task once every record queued before the call is written: on the
   * writer thread, or right here without one. Never waits, so it is usable
   * under the Windows loader lock.
   */
  void after_queue(const std::function<void()>& task) {
    if (worker_.joinable()) {
      std::unique_lock<std::mutex> lock(queue_mutex_);
      if (!stopping_) {
        tasks_.push_back(task);
        lock.unlock();
        wake_.notify_one();
        return;
      }
    }
    task();
  }

  /** The writer thread keeps records queued until release_hold() or the timeout. */
  template <typename Duration>
  void hold(Duration timeout) {
    std::lock_guard<std::mutex> lock(queue_mutex_);
    held_ = true;
    hold_until_ = std::chrono::steady_clock::now() + timeout;
  }

  void release_hold() {
    {
      std::lock_guard<std::mutex> lock(queue_mutex_);
      held_ = false;
    }
    wake_.notify_all();
  }

  /** Flush and close every output; called once, before the plugins are detached. */
  void close_outputs() {
    std::unique_lock<std::recursive_mutex> out(output_mutex_, std::defer_lock);
    bool locked = lock_within(out, exit_lock_timeout());
    std::shared_ptr<const plugin_registry::output_list> outputs = registry_.outputs();
    for (size_t i = 0; i < outputs->size(); i++) {
      (*outputs)[i]->flush(true);
      (*outputs)[i]->close();
    }
    if (locked) out.unlock();
  }

 private:
  // at process exit the holder of a lock may be a thread the system already killed
  static std::chrono::milliseconds exit_lock_timeout() { return std::chrono::milliseconds(2000); }

  /** try_lock until the timeout; timed mutexes are avoided, sanitizers do not see their locking. */
  template <typename Mutex>
  static bool lock_within(std::unique_lock<Mutex>& lock, std::chrono::milliseconds timeout) {
    std::chrono::steady_clock::time_point deadline = std::chrono::steady_clock::now() + timeout;
    while (!lock.try_lock()) {
      if (std::chrono::steady_clock::now() >= deadline) return false;
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return true;
  }

  bool on_worker_thread() const { return std::this_thread::get_id() == worker_id_; }

  void write_now(const log_record& record) {
    std::unique_lock<std::recursive_mutex> out(output_mutex_);
    std::shared_ptr<const plugin_registry::output_list> outputs = registry_.outputs();
    for (size_t i = 0; i < outputs->size(); i++) (*outputs)[i]->write(record.verb_level, record.hdr, record.text);
  }

  void run() {
    platform::set_current_thread_name("logger_thread");

    while (true) {
      std::deque<log_record> batch;
      std::vector<std::function<void()> > tasks;
      uint64_t last = 0;
      {
        std::unique_lock<std::mutex> lock(queue_mutex_);
        while (!stopping_ && (held_ || (queue_.empty() && tasks_.empty()))) {
          if (!held_)
            wake_.wait(lock);
          else if (wake_.wait_until(lock, hold_until_) == std::cv_status::timeout)
            held_ = false;
        }
        if (queue_.empty() && !tasks_.empty()) {
          tasks.swap(tasks_);
        } else {
          if (queue_.empty()) break;  // stopping and nothing left
          batch.swap(queue_);
          last = pushed_;
        }
      }
      if (!tasks.empty()) {  // records queued before them are written
        for (size_t i = 0; i < tasks.size(); i++) tasks[i]();
        continue;
      }
      space_.notify_all();

      {
        std::unique_lock<std::recursive_mutex> out(output_mutex_);
        std::shared_ptr<const plugin_registry::output_list> outputs = registry_.outputs();
        for (size_t r = 0; r < batch.size(); r++)
          for (size_t i = 0; i < outputs->size(); i++)
            (*outputs)[i]->write(batch[r].verb_level, batch[r].hdr, batch[r].text);
      }

      {
        std::lock_guard<std::mutex> lock(queue_mutex_);
        written_ = last;
      }
      done_.notify_all();
    }
  }

  const plugin_registry& registry_;
  const options options_;

  std::mutex queue_mutex_;
  std::condition_variable wake_;   // queue got records or stop requested
  std::condition_variable space_;  // queue got room
  std::condition_variable done_;   // written_ advanced
  std::deque<log_record> queue_;
  std::vector<std::function<void()> > tasks_;  // after_queue() tasks, run once queue_ is empty
  bool held_;                                   // hold(): leave queue_ alone until hold_until_
  std::chrono::steady_clock::time_point hold_until_;
  bool stopping_;
  uint64_t pushed_;   // records ever queued
  uint64_t written_;  // records ever written

  std::recursive_mutex output_mutex_;
  std::atomic<int> reconfiguring_depth_;                 // outputs_lock nesting, changed under output_mutex_
  std::atomic<std::thread::id> reconfiguring_thread_;  // its holder
  std::thread worker_;
  std::thread::id worker_id_;
};

}  // namespace detail
}  // namespace logging

#endif /*LOGGER_CORE_RECORD_DISPATCHER_HEADER*/
