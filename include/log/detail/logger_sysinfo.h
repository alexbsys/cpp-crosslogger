// System information dump written at session start when LogSysInfo is on.

#ifndef LOGGER_SYSINFO_HEADER
#define LOGGER_SYSINFO_HEADER

#include <log/detail/logger_strutils.h>
#include <log/detail/logger_utils.h>
#include <log/logger_config.h>
#include <log/logger_pdefs.h>
#include <log/logger_pdetect.h>
#include <log/logger_sysinclib.h>
#include <log/platform/sysinfo.h>

#if LOG_USE_MODULEDEFINITION
#include <log/detail/logger_moddef.h>
#endif /*LOG_USE_MODULEDEFINITION*/

#include <sstream>
#include <string>

namespace logging {
namespace detail {

static std::string query_system_info() {
  std::stringstream system_info;
  system_info << "*********** SYSTEM INFORMATION *************" << std::endl;

  system_info << platform::os_description();

  std::string host_name = platform::host_name();
  if (!host_name.empty()) system_info << "Host Name: " << host_name << std::endl;

  system_info << "Current user SID: " << platform::user_id() << std::endl;
  system_info << "Current user name: " << platform::user_name() << std::endl;

  system_info << "--- MEMORY ---" << std::endl;
  system_info << platform::memory_status() << std::endl;

  system_info << "--- CURRENT MODULE ---" << std::endl;

#if LOG_USE_MODULEDEFINITION
  module_entry_t module;
  if (module_definition::query_module((void*)&query_system_info, module)) {
    system_info << "Module Name: " << module.image_name << std::endl;

    if (module.file_version.size()) system_info << "Module file version: " << module.file_version << std::endl;
    if (module.file_description.size())
      system_info << "Module file description: " << module.file_description << std::endl;
    if (module.product_version.size()) system_info << "Product version: " << module.product_version << std::endl;
    if (module.company_name.size()) system_info << "Module company name: " << module.company_name << std::endl;
    if (module.lang_id) system_info << "Module language ID: " << str::stringformat("%.X", module.lang_id) << std::endl;
  } else {
    system_info << "Module Name: " << utils::get_module_full_file_name() << std::endl;
  }
#else   // LOG_USE_MODULEDEFINITION
  system_info << "Module Name: " << utils::get_module_full_file_name() << std::endl;
#endif  // LOG_USE_MODULEDEFINITION

  system_info << "--- SYSTEM PATHS ---" << std::endl;
  struct {
    const char* label;
    const char* macro;
  } paths[] = {{"Windows dir", "WINDOWSPATH"}, {"System dir", "SYSTEMPATH"}};
  for (size_t i = 0; i < sizeof(paths) / sizeof(paths[0]); i++) {
    std::string dir;
    if (platform::special_directory(paths[i].macro, dir)) system_info << paths[i].label << ": " << dir << std::endl;
  }
  system_info << "Temp dir: " << platform::temp_directory() << std::endl;
  system_info << "Current dir: " << platform::current_directory() << std::endl;

  system_info << "********************************************" << std::endl;
  return system_info.str();
}

}  // namespace detail
}  // namespace logging

#endif /*LOGGER_SYSINFO_HEADER*/
