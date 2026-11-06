#ifndef LOGGER_PLATFORM_SYSINFO_POSIX_HEADER
#define LOGGER_PLATFORM_SYSINFO_POSIX_HEADER

#include <log/platform/sysinfo.h>

#include <pwd.h>
#include <stdio.h>
#include <sys/utsname.h>
#include <unistd.h>

#if defined(LOG_PLATFORM_LINUX) || defined(LOG_PLATFORM_ANDROID)
#include <sys/sysinfo.h>
#define LOG_PLATFORM_HAVE_SYSINFO 1
#endif

namespace logging {
namespace detail {
inline namespace LOG_ABI_NAMESPACE {
namespace platform {

inline std::string os_description() {
  std::string result;
  struct utsname os;
  if (uname(&os) == 0) {
    result += std::string("OS: ") + os.sysname + " " + os.release + " " + os.version + "\n";
    result += std::string("Processor architecture: ") + os.machine;
  } else {
    result += "Processor architecture: unknown";
  }

  char line[128];
  long cpus = sysconf(_SC_NPROCESSORS_ONLN);
  if (cpus > 0) {
    snprintf(line, sizeof(line), ", count: %ld", cpus);
    result += line;
  }
  result += "\n";

#ifdef LOG_PLATFORM_HAVE_SYSINFO
  struct sysinfo info;
  if (sysinfo(&info) == 0) {
    snprintf(line, sizeof(line), "Uptime, seconds: %ld\n", static_cast<long>(info.uptime));
    result += line;
  }
#endif
  return result;
}

inline std::string host_name() {
  struct utsname os;
  if (uname(&os) != 0) return std::string();
  return os.nodename;
}

inline std::string user_name() {
  struct passwd* pass = getpwuid(getuid());
  return pass ? pass->pw_name : "(unknown)";
}

inline std::string user_id() {
  char text[64];
  snprintf(text, sizeof(text), "%lu:%lu", static_cast<unsigned long>(getuid()), static_cast<unsigned long>(getgid()));
  return text;
}

inline std::string memory_status() {
#ifdef LOG_PLATFORM_HAVE_SYSINFO
  struct sysinfo info;
  if (sysinfo(&info) != 0) return std::string();

  unsigned long long unit = info.mem_unit ? info.mem_unit : 1;
  char text[512];
  snprintf(text, sizeof(text),
           "Total RAM %llu, total swap %llu, total high %llu\n"
           "Free RAM %llu, free swap %llu, free high %llu\n"
           "Mem used by buffers %llu, shared RAM %llu\n"
           "Process count: %u\n"
           "Avg load 1 min : 5 min : 15 min  --  %.2f:%.2f:%.2f",
           info.totalram * unit, info.totalswap * unit, info.totalhigh * unit, info.freeram * unit,
           info.freeswap * unit, info.freehigh * unit, info.bufferram * unit, info.sharedram * unit,
           static_cast<unsigned>(info.procs), info.loads[0] / 65536.0, info.loads[1] / 65536.0,
           info.loads[2] / 65536.0);
  return text;
#else
  return std::string();
#endif
}

}  // namespace platform
}  // namespace LOG_ABI_NAMESPACE
}  // namespace detail
}  // namespace logging

#endif /*LOGGER_PLATFORM_SYSINFO_POSIX_HEADER*/
