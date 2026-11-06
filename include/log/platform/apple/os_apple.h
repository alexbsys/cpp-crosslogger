// macOS / iOS hooks for platform/posix/platform_posix.h
#ifndef LOGGER_PLATFORM_OS_APPLE_HEADER
#define LOGGER_PLATFORM_OS_APPLE_HEADER

#include <log/platform/api.h>

#include <dlfcn.h>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <mach/mach.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace logging {
namespace detail {
inline namespace LOG_ABI_NAMESPACE {
namespace platform {
namespace os {

inline std::string executable_path() {
  char path[4096];
  uint32_t size = sizeof(path);
  if (_NSGetExecutablePath(path, &size) != 0) return std::string();
  return path;
}

inline unsigned long thread_id() {
  uint64_t tid = 0;
  pthread_threadid_np(NULL, &tid);
  return static_cast<unsigned long>(tid);
}

inline void set_current_thread_name(const char* name) { pthread_setname_np(name); }

inline std::string temp_directory() {
  const char* dir = getenv("TMPDIR");
  return dir && *dir ? std::string(dir) : std::string(P_tmpdir);
}

inline bool query_page(intptr_t address, int& access) {
  vm_address_t region = static_cast<vm_address_t>(address);
  vm_size_t size = 0;
  vm_region_basic_info_data_64_t info;
  mach_msg_type_number_t count = VM_REGION_BASIC_INFO_COUNT_64;
  mach_port_t object_name = MACH_PORT_NULL;

  kern_return_t kr = vm_region_64(mach_task_self(), &region, &size, VM_REGION_BASIC_INFO_64,
                                  reinterpret_cast<vm_region_info_t>(&info), &count, &object_name);
  if (kr != KERN_SUCCESS) return false;

  // vm_region returns the next region when nothing is mapped at the address
  if (region > static_cast<vm_address_t>(address)) return false;

  access = ((info.protection & VM_PROT_READ) ? kPageRead : 0) | ((info.protection & VM_PROT_WRITE) ? kPageWrite : 0) |
           ((info.protection & VM_PROT_EXECUTE) ? kPageExec : 0);
  return true;
}

inline bool query_modules(std::list<module_entry_t>& modules) {
  uint32_t count = _dyld_image_count();
  for (uint32_t i = 0; i < count; i++) {
    const struct mach_header* header = _dyld_get_image_header(i);
    const char* name = _dyld_get_image_name(i);
    if (!header || !name) continue;

    module_entry_t e;
    e.image_name = name;
    const char* slash = strrchr(name, '/');
    e.module_name = slash ? slash + 1 : name;
    e.base_address = reinterpret_cast<intptr_t>(header);

    // size of the __TEXT segment, which starts at the header
    const struct load_command* cmd = NULL;
    uint32_t ncmds = 0;
    if (header->magic == MH_MAGIC_64) {
      cmd = reinterpret_cast<const struct load_command*>(reinterpret_cast<const struct mach_header_64*>(header) + 1);
      ncmds = header->ncmds;
    } else if (header->magic == MH_MAGIC) {
      cmd = reinterpret_cast<const struct load_command*>(header + 1);
      ncmds = header->ncmds;
    }

    for (uint32_t j = 0; cmd && j < ncmds; j++) {
      if (cmd->cmd == LC_SEGMENT_64) {
        const struct segment_command_64* seg = reinterpret_cast<const struct segment_command_64*>(cmd);
        if (!strcmp(seg->segname, "__TEXT")) e.size = static_cast<unsigned long>(seg->vmsize);
      } else if (cmd->cmd == LC_SEGMENT) {
        const struct segment_command* seg = reinterpret_cast<const struct segment_command*>(cmd);
        if (!strcmp(seg->segname, "__TEXT")) e.size = static_cast<unsigned long>(seg->vmsize);
      }
      cmd = reinterpret_cast<const struct load_command*>(reinterpret_cast<const char*>(cmd) + cmd->cmdsize);
    }

    int link_version = NSVersionOfLinkTimeLibrary(name);
    int run_version = NSVersionOfRunTimeLibrary(name);
    char version[32];
    snprintf(version, sizeof(version), "%d", link_version == -1 ? run_version : link_version);
    e.file_version = version;

    modules.push_back(e);
  }
  return true;
}

inline bool in_main_program(const void* address) {
  // image 0 is the main executable
  const struct mach_header* main_header = _dyld_get_image_header(0);
  Dl_info info;
  if (!main_header || !dladdr(address, &info)) return false;
  return info.dli_fbase == main_header;
}

inline void debug_output(const char* text) { fputs(text, stderr); }

}  // namespace os
}  // namespace platform
}  // namespace LOG_ABI_NAMESPACE
}  // namespace detail
}  // namespace logging

#endif /*LOGGER_PLATFORM_OS_APPLE_HEADER*/
