// Compatibility name for the Windows registry helper, now in platform/windows/registry_windows.h.
// Portable code uses platform::read_registry_tree().
#ifndef LOGGER_WIN_REGISTRY_HEADER
#define LOGGER_WIN_REGISTRY_HEADER

#include <log/platform/windows/registry_windows.h>

namespace logging {
namespace detail {

typedef platform::win::registry_helper log_registry_helper;

}  // namespace detail
}  // namespace logging

#endif /*LOGGER_WIN_REGISTRY_HEADER*/
