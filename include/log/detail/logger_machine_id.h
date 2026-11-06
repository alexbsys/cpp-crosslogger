// Stable 32-bit id of the host, derived from its name. Not used by the logger itself.

#ifndef LOGGER_MACHINE_ID_HEADER
#define LOGGER_MACHINE_ID_HEADER

#include <log/logger_config.h>
#include <log/logger_pdetect.h>
#include <log/logger_pdefs.h>
#include <log/platform/sysinfo.h>

#include <stdint.h>

namespace logging {
namespace detail {

inline uint32_t get_machine_id() {
  std::string name = platform::host_name();
  uint32_t hash = 2166136261u;  // FNV-1a
  for (size_t i = 0; i < name.size(); i++) {
    hash ^= static_cast<unsigned char>(name[i]);
    hash *= 16777619u;
  }
  return hash;
}

}  // namespace detail
}  // namespace logging

#endif /*LOGGER_MACHINE_ID_HEADER*/
