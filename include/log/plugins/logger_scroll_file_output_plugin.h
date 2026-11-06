

#ifndef LOGGER_SCROLL_FILE_OUTPUT_PLUGIN_HEADER
#define LOGGER_SCROLL_FILE_OUTPUT_PLUGIN_HEADER

#include <log/logger_config.h>
#include <log/logger_pdetect.h>
#include <log/logger_pdefs.h>
#include <log/logger_interfaces.h>
#include <log/logger_verbose.h>

#include <log/detail/logger_utils.h>
#include <log/detail/logger_cfgfn.h>
#include <log/detail/logger_xprintf.h>

#include <log/platform/platform.h>

#include <fstream>
#include <map>
#include <vector>

#define LOGGER_HAVE_BUILTIN_SCROLL_FILE_OUTPUT_PLUGIN  1

namespace logging {

class logger_scroll_file_output_plugin : public logger_output_plugin_interface {
public:
  virtual ~logger_scroll_file_output_plugin() {}

  logger_scroll_file_output_plugin(const char* output_name = NULL)
    : current_file_size_(0)
    , pending_run_scroll_(false)
    , name_(output_name == NULL ? std::string() : output_name)
    , logger_(nullptr) {
  }

  const char* type() const LOG_METHOD_OVERRIDE {
    return "file_output";
  }

  const char* name() const LOG_METHOD_OVERRIDE {
    return name_.c_str();
  }

  bool attach(logger_interface* logger) LOG_METHOD_OVERRIDE {
    logger_ = logger;
    return true;
  }

  void config_updated(const logging::cfg::KeyValueTypeList& config) LOG_METHOD_OVERRIDE {
    const char* kDefaultLogFileName = "$(EXEFILENAME).log";

    using namespace detail;

    std::string prev_full_log_file_path = config_.full_log_file_path_;
    std::string prev_log_path = config_.log_path_;

    config_.scroll_file_size_ = detail::cfg::get_logcfg_int(config, type(), name(), "ScrollFileSize", 0);
    config_.log_path_ = detail::cfg::get_logcfg_string(config, type(), name(), "LogPath", ".");
    config_.verbose_level_ = detail::cfg::get_logcfg_int(config, type(), name(), "Verbose", logger_verbose_all);

    std::string default_name(kDefaultLogFileName);
    if (logger_)
      default_name = logger_->process_config_macros_value(default_name);

    config_.log_file_name_ = detail::cfg::get_logcfg_string(config, type(), name(), "LogFileName", default_name);
    config_.scroll_file_count_ = detail::cfg::get_logcfg_int(config, type(), name(), "ScrollFileCount", 0);
    config_.scroll_file_every_run_ = detail::cfg::get_logcfg_int(config, type(), name(), "ScrollFileEveryRun", 0) ? true : false;
    config_.create_log_directory_ = detail::cfg::get_logcfg_int(config, type(), name(), "CreateLogDirectory", 1) ? true : false;
    config_.flush_every_write_ = detail::cfg::get_logcfg_int(config, type(), name(), "FlushFileEveryWrite", 0) ? true : false;

    config_.full_log_file_path_ = config_.log_path_ + detail::utils::get_path_separator() + config_.log_file_name_;

    if (config_.log_path_ != prev_log_path && config_.create_log_directory_) {
      utils::create_directory_path(config_.log_path_);
    }

    if (prev_full_log_file_path != config_.full_log_file_path_) {
      // the run rotation happens once, right before the first write to the new file
      close();
      current_file_size_ = 0;
      pending_run_scroll_ = config_.scroll_file_every_run_;
    }
  }


  /**
  * \brief    write method. Called every write to file operation
  */
  virtual void write(int verb_level, const std::string& hdr, const std::string& what) LOG_METHOD_OVERRIDE {
    if ((verb_level & config_.verbose_level_) == 0)
      return;

    std::string str = hdr;
    if (hdr.size()) str.append(" ");
    str += what + std::string("\n");

#if LOG_ANDROID_SYSLOG
    // copy every file line to logcat
    detail::platform::debug_output(str.c_str());
#endif  // LOG_ANDROID_SYSLOG

    if (pending_run_scroll_) {
      pending_run_scroll_ = false;
      scroll_files(true);
    }

    if (!stream_.is_open()) {
      stream_.open(config_.full_log_file_path_.c_str(), std::ios::app);
    }

    if (!stream_.is_open()) {
      return;
    }

    if (is_need_scroll_files()) {
      scroll_files();
    }

    stream_ << str;
    current_file_size_ += static_cast<int>(str.size());

    if (config_.flush_every_write_) {
      stream_.flush();
      stream_.close();
    }

  }

  void flush(bool wait_ack) LOG_METHOD_OVERRIDE {
    (void) wait_ack;
//#if !LOG_ANDROID_SYSLOG
    if (!config_.flush_every_write_ && stream_.is_open())
      stream_.flush();

//#endif
  }

  void close() LOG_METHOD_OVERRIDE {
//#if !LOG_ANDROID_SYSLOG
    if (stream_.is_open())
      stream_.close();
//#endif
  }

  virtual void detach(logger_interface* logger) LOG_METHOD_OVERRIDE {
    (void)logger;
    flush(true);
    close();
    logger_ = nullptr;
  }

protected:
  /** Get current log file index. Used for log files scrolling */
  static int get_log_file_index(const std::string& name) {
    size_t last_point_pos = name.find_last_of('.');
    if (last_point_pos == std::string::npos)
      return 0;

    std::string idx = name.substr(last_point_pos);

    if (idx.size())
      idx = idx.substr(1);

    for (size_t i = 0; i < idx.size(); i++)
      if (!isdigit(idx[i]))
        return -1;

    return atoi(idx.c_str());
  }

  /** Check that files need to be scrolled now */
  bool is_need_scroll_files() const {
    if (!config_.scroll_file_size_) return false;
    int file_size = current_file_size_;
    return file_size > static_cast<int>(config_.scroll_file_size_);
  }

  /**  Scroll log files if needed */
//#if !LOG_ANDROID_SYSLOG

  void scroll_files(bool force = false) {
    using namespace detail;

    if (!force && !config_.scroll_file_size_) return;

    bool need_scroll = force;
    if (!need_scroll)
      need_scroll = is_need_scroll_files();

    if (need_scroll) {
      std::map<int, std::string> log_files;
      int max_index = 0;

      current_file_size_ = 0;

      // rotated copies are "<log file name>.<index>", index starts at 1
      const std::string prefix = config_.log_file_name_ + ".";
      std::vector<std::string> names;
      detail::platform::list_directory(config_.log_path_, names);

      for (size_t i = 0; i < names.size(); i++) {
        const std::string& name = names[i];
        if (name.size() <= prefix.size() || name.compare(0, prefix.size(), prefix) != 0) continue;

        int index = get_log_file_index(name);
        if (index <= 0) continue;

        if (index > max_index) max_index = index;
        log_files.insert(std::pair<int, std::string>(index, name));
      }

      if (stream_.is_open()) {
        stream_.flush();
        stream_.close();
      }

      for (unsigned int i = max_index; i > 0; i--) {
        if (log_files.find(i) == log_files.end())
          continue;

        unsigned int new_index = i + 1;
        const std::string& name = log_files[i];

        if (config_.scroll_file_count_ &&
          config_.scroll_file_count_ < new_index) {
          std::string file_path_for_delete = config_.log_path_ + utils::get_path_separator() + name;

          utils::delete_file(file_path_for_delete);
          continue;
        }

        std::string new_index_buffer = detail::str::stringformat("%d", new_index);

        std::string new_name =
          name.substr(0, name.find_last_of('.')) + std::string(".") + new_index_buffer;

        utils::move_file((config_.log_path_ + utils::get_path_separator() + name),
          (config_.log_path_ + utils::get_path_separator() + new_name));
      }

      utils::move_file(config_.full_log_file_path_, config_.full_log_file_path_ + ".1");

      if (!config_.flush_every_write_) {
        if (!stream_.is_open())
          stream_.open(config_.full_log_file_path_.c_str(), std::ios::app);
      }
    }
  }
//#endif

  struct file_output_config_type {
    std::string log_path_;
    std::string log_file_name_;
    std::string full_log_file_path_;
    bool flush_every_write_;
    size_t scroll_file_size_;
    size_t scroll_file_count_;
    bool scroll_file_every_run_;
    bool create_log_directory_;
    int verbose_level_;

    file_output_config_type() :
      flush_every_write_(false), scroll_file_size_(0),
      scroll_file_count_(0), scroll_file_every_run_(false), 
      create_log_directory_(true), 
      verbose_level_(logger_verbose_all)
    {}
  };

  file_output_config_type config_;

private:
//#if !LOG_ANDROID_SYSLOG
  std::ofstream stream_;
//#endif

  int current_file_size_;
  bool pending_run_scroll_;
  std::string name_;
  logger_interface* logger_;
};


class logger_scroll_file_output_plugin_factory : public logger_plugin_default_factory<logger_scroll_file_output_plugin> {
public:
  logger_scroll_file_output_plugin_factory() 
    : logger_plugin_default_factory<logger_scroll_file_output_plugin>("file_output", kLogPluginTypeOutput) {}
  virtual ~logger_scroll_file_output_plugin_factory() {}
};

}//namespace logging

#endif /*LOGGER_SCROLL_FILE_OUTPUT_PLUGIN_HEADER*/
