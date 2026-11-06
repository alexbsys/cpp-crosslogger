// Logger implementation part
// This file must be included from C++ part
//
// The shared page lets binaries built separately (even against different logger
// versions) find one logger instance in the process. The first module that
// creates a logger maps a small page at the first free candidate address and
// publishes the logger pointer there; other modules scan the same addresses.
//
// Page layout (fields are 4 bytes unless noted):
//   +0   signature 1 (0x12345678)
//   +4   signature 2 (0xA0B0C0D0)
//   +8   layout version: 0 in pages of version 1 loggers, 2 since
//   +12  flags (layout version 2): kSharedFlagOwnerDefined
//   +16  logger_interface* (pointer size) - the shared logger, read by every version

#ifndef LOGGER_SHARED_MEMORY_HEADER
#define LOGGER_SHARED_MEMORY_HEADER

#include <log/logger_config.h>
#include <log/platform/platform.h>

#include <stdint.h>
#include <string.h>

namespace logging {
namespace detail {

struct shared_obj {
  /** Logger shared memory page start */
  static const intptr_t start_shared_page = 0x04320000;
  static const int shared_page_size = 0x100000;
  static const int shared_pages_find = 0x30;

  /** Size of page in shared memory for logger */
  static const unsigned long shared_page_mem_size = 0x100;

  /** Signature for detect shared instance of logger */
  static const unsigned long shared_mem_signature_1 = 0x12345678;

  /** Second signature for detect shared instance of logger (to prevent unexpected coincidence) */
  static const unsigned long shared_mem_signature_2 = 0xA0B0C0D0;

  static const unsigned int shared_layout_version = 2;

  /** A module defined with DEFINE_LOGGER_OWNER owns the shared logger. */
  static const unsigned int kSharedFlagOwnerDefined = 1;

  /**
  * \brief   Create the shared page and publish the object in it
  * \param   object_id       Shared object ID, must be 0 for now
  * \param   object          Pointer to object
  * \return  The page, NULL if no candidate address is free
  */
  static void* create_shared_object(unsigned char object_id, void* object) {
    intptr_t first = get_start_address(object_id);
    for (intptr_t page = first; page < first + (shared_pages_find * shared_page_size); page += shared_page_size) {
      void* mem = platform::allocate_page_at(page, shared_page_mem_size);
      if (!mem) continue;

      memset(mem, 0, shared_page_mem_size);
      field(page, 0) = static_cast<unsigned int>(shared_mem_signature_1);
      field(page, 1) = static_cast<unsigned int>(shared_mem_signature_2);
      field(page, 2) = shared_layout_version;
      object_slot(page) = reinterpret_cast<intptr_t>(object);
      return mem;
    }
    return NULL;
  }

  /**
  * \brief    Find the shared page
  * \param    object_id    Shared object ID value which used in create_shared_object method
  * \return   Page address or 0
  */
  static intptr_t try_find_shared_object_page(unsigned short object_id) {
    (void)object_id;

    for (intptr_t page = start_shared_page; page < start_shared_page + (shared_pages_find * shared_page_size);
         page += shared_page_size) {
      int access = 0;
      if (!platform::query_page(page, access)) continue;
      if ((access & platform::kPageRead) == 0 || (access & platform::kPageWrite) == 0) continue;
      if (field(page, 0) != shared_mem_signature_1 || field(page, 1) != shared_mem_signature_2) continue;
      return page;
    }
    return 0;
  }

  /** The published object, NULL if there is no shared page. */
  static void* try_find_shared_object(unsigned short object_id) {
    intptr_t page = try_find_shared_object_page(object_id);
    return page ? reinterpret_cast<void*>(object_slot(page)) : NULL;
  }

  /** Replace the published object; false if there is no shared page. */
  static bool publish_shared_object(unsigned short object_id, void* object) {
    intptr_t page = try_find_shared_object_page(object_id);
    if (!page) return false;
    object_slot(page) = reinterpret_cast<intptr_t>(object);
    return true;
  }

  /** Flags of a version 2 page; 0 for a version 1 page or no page. */
  static unsigned int shared_flags(unsigned short object_id) {
    intptr_t page = try_find_shared_object_page(object_id);
    if (!page || field(page, 2) < shared_layout_version) return 0;
    return field(page, 3);
  }

  /** Set flags, upgrading a version 1 page (its reserved fields are zero, older loggers ignore them). */
  static bool set_shared_flags(unsigned short object_id, unsigned int flags) {
    intptr_t page = try_find_shared_object_page(object_id);
    if (!page) return false;
    if (field(page, 2) < shared_layout_version) {
      field(page, 3) = 0;
      field(page, 2) = shared_layout_version;
    }
    field(page, 3) |= flags;
    return true;
  }

  /** Release the shared page */
  static bool free_shared_object(unsigned char object_id) {
    intptr_t page = try_find_shared_object_page(object_id);
    if (!page) return false;
    return platform::free_page(reinterpret_cast<void*>(page), shared_page_mem_size);
  }

 private:
  static intptr_t get_start_address(unsigned char object_id) {
    return start_shared_page + ((intptr_t)object_id << 22);
  }

  static volatile unsigned int& field(intptr_t page, int index) {
    return reinterpret_cast<volatile unsigned int*>(page)[index];
  }

  static volatile intptr_t& object_slot(intptr_t page) {
    return *reinterpret_cast<volatile intptr_t*>(page + 4 * sizeof(unsigned int));
  }
};

}//namespace detail
}//namespace logging

#endif /*LOGGER_SHARED_MEMORY_HEADER*/
