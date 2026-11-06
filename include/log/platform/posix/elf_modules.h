// Module enumeration for ELF systems through dl_iterate_phdr (Linux, Android, BSD, Solaris).
#ifndef LOGGER_PLATFORM_ELF_MODULES_HEADER
#define LOGGER_PLATFORM_ELF_MODULES_HEADER

#include <log/platform/api.h>

#include <link.h>
#include <stdio.h>
#include <string.h>

namespace logging {
namespace detail {
inline namespace LOG_ABI_NAMESPACE {
namespace platform {
namespace elf {

struct modules_query {
  std::list<module_entry_t>* modules;
  std::string executable;
};

inline int collect_module(struct dl_phdr_info* info, size_t size, void* data) {
  modules_query* query = static_cast<modules_query*>(data);
  if (!info || size < sizeof(struct dl_phdr_info)) return 0;

  module_entry_t e;
  e.base_address = static_cast<intptr_t>(info->dlpi_addr);

  // the main program has no name in its entry
  e.image_name = (info->dlpi_name && *info->dlpi_name) ? std::string(info->dlpi_name) : query->executable;

  size_t last_delim = e.image_name.find_last_of('/');
  e.module_name = last_delim == std::string::npos ? e.image_name : e.image_name.substr(last_delim + 1);

  for (int j = 0; j < info->dlpi_phnum; j++) {
    unsigned long end = static_cast<unsigned long>(info->dlpi_phdr[j].p_vaddr + info->dlpi_phdr[j].p_memsz);
    if (e.size < end) e.size = end;
  }

  query->modules->push_back(e);
  return 0;
}

inline bool query_modules(std::list<module_entry_t>& modules, const std::string& executable) {
  modules_query query;
  query.modules = &modules;
  query.executable = executable;
  dl_iterate_phdr(&collect_module, &query);
  return true;
}

struct address_query {
  uintptr_t address;
  bool found;
};

inline int check_main_program(struct dl_phdr_info* info, size_t size, void* data) {
  address_query* query = static_cast<address_query*>(data);
  if (!info || size < sizeof(struct dl_phdr_info)) return 1;

  for (int j = 0; j < info->dlpi_phnum; j++) {
    if (info->dlpi_phdr[j].p_type != PT_LOAD) continue;
    uintptr_t start = static_cast<uintptr_t>(info->dlpi_addr + info->dlpi_phdr[j].p_vaddr);
    uintptr_t end = start + static_cast<uintptr_t>(info->dlpi_phdr[j].p_memsz);
    if (query->address >= start && query->address < end) query->found = true;
  }
  return 1;  // the first entry is the main program, stop after it
}

inline bool in_main_program(const void* address) {
  address_query query;
  query.address = reinterpret_cast<uintptr_t>(address);
  query.found = false;
  dl_iterate_phdr(&check_main_program, &query);
  return query.found;
}

/** Parses /proc/self/maps (Linux) or /proc/curproc/map (FreeBSD). */
inline bool query_page_from_proc(intptr_t address, int& access) {
  unsigned long addr = static_cast<unsigned long>(address);

  FILE* maps = fopen("/proc/self/maps", "r");
  if (maps) {
    // 08048000-0804c000 r-xp 00000000 03:03 1010107    /bin/cat
    unsigned long lower, upper;
    char r, w, x;
    bool found = false;
    while (fscanf(maps, "%lx-%lx %c%c%c", &lower, &upper, &r, &w, &x) == 5) {
      if (addr >= lower && addr < upper) {
        access = (r == 'r' ? kPageRead : 0) | (w == 'w' ? kPageWrite : 0) | (x == 'x' ? kPageExec : 0);
        found = true;
        break;
      }
      int c;
      while ((c = fgetc(maps)) != '\n' && c != EOF) {
      }
      if (c == EOF) break;
    }
    fclose(maps);
    return found;
  }

  maps = fopen("/proc/curproc/map", "r");
  if (maps) {
    // 0x804800 0x805500 13 15 0xc6e18960 r-x 21 0x0 COW NC vnode
    unsigned long lower, upper, ignore_long;
    int ignore_int;
    char r, w, x;
    bool found = false;
    while (fscanf(maps, "0x%lx 0x%lx %d %d 0x%lx %c%c%c", &lower, &upper, &ignore_int, &ignore_int, &ignore_long, &r,
                  &w, &x) == 8) {
      if (addr >= lower && addr < upper) {
        access = (r == 'r' ? kPageRead : 0) | (w == 'w' ? kPageWrite : 0) | (x == 'x' ? kPageExec : 0);
        found = true;
        break;
      }
      int c;
      while ((c = fgetc(maps)) != '\n' && c != EOF) {
      }
      if (c == EOF) break;
    }
    fclose(maps);
    return found;
  }

  return false;
}

}  // namespace elf
}  // namespace platform
}  // namespace LOG_ABI_NAMESPACE
}  // namespace detail
}  // namespace logging

#endif /*LOGGER_PLATFORM_ELF_MODULES_HEADER*/
