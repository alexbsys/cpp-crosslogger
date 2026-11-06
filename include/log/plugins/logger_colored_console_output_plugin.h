#ifndef LOGGER_COLORED_CONSOLE_OUTPUT_PLUGIN_HEADER
#define LOGGER_COLORED_CONSOLE_OUTPUT_PLUGIN_HEADER

#include <log/logger_config.h>
#include <log/logger_pdetect.h>
#include <log/logger_pdefs.h>
#include <log/logger_interfaces.h>
#include <log/logger_sysinclib.h>
#include <log/logger_verbose.h>

#include <log/detail/logger_utils.h>
#include <log/detail/logger_cfgfn.h>
#include <log/platform/platform.h>

#include <stdio.h>

#define LOGGER_HAVE_COLORED_CONSOLE_OUTPUT_PLUGIN  1

namespace logging {

class logger_colored_console_output_plugin : public logger_output_plugin_interface {
public:
  virtual ~logger_colored_console_output_plugin() LOG_METHOD_OVERRIDE {}

  logger_colored_console_output_plugin(const char* output_name = NULL)
    : name_(output_name == NULL ? std::string() : output_name) {
  }

  const char* type() const LOG_METHOD_OVERRIDE {
    return "console_output";
  }

  const char* name() const LOG_METHOD_OVERRIDE {
    return name_.c_str();
  }

  void config_updated(const logging::cfg::KeyValueTypeList& config) LOG_METHOD_OVERRIDE {
    (void)config;
    using namespace detail;
  }
  
  /**
  * \brief    write method. Called every write to file operation
  */
  virtual void write(int verb_level, const std::string& hdr, const std::string& what) LOG_METHOD_OVERRIDE {
    std::string str = hdr;
    if (hdr.size()) str.append(" ");
    str += what + std::string("\n");

    detail::platform::console_write(verb_level, str);
  }

  void flush(bool wait_ack) LOG_METHOD_OVERRIDE {
    (void)wait_ack;
    fflush(stdout);
  }

  void close() LOG_METHOD_OVERRIDE {
  }

protected:

  struct console_output_config {
    bool flush_every_write_;

    console_output_config() :
      flush_every_write_(false) {}
  };

  console_output_config config_;

private:
  std::string name_;
};

class logger_colored_console_output_plugin_factory : public logger_plugin_default_factory<logger_colored_console_output_plugin> {
public:
  logger_colored_console_output_plugin_factory()
    : logger_plugin_default_factory<logger_colored_console_output_plugin>("console_output", kLogPluginTypeOutput) {}
  virtual ~logger_colored_console_output_plugin_factory() LOG_METHOD_OVERRIDE {}
};

}//namespace logging

#endif /*LOGGER_COLORED_CONSOLE_OUTPUT_PLUGIN_HEADER*/
