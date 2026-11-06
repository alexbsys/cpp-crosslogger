// Exact count of live operator new bytes in the test binary. Unlike the
// allocator statistics it does not include blocks the allocator keeps cached
// per thread, so it is stable when other threads free memory.
#include "alloc_counter.h"

#include <stdlib.h>

#include <atomic>
#include <new>

namespace {

std::atomic<long long> live_bytes(0);

// keeps the payload aligned for any fundamental type
const size_t kHeader = 16;

void* counted_alloc(size_t size) {
  void* block = malloc(size + kHeader);
  if (!block) return NULL;
  *static_cast<size_t*>(block) = size;
  live_bytes += static_cast<long long>(size);
  return static_cast<char*>(block) + kHeader;
}

void counted_free(void* p) {
  if (!p) return;
  void* block = static_cast<char*>(p) - kHeader;
  live_bytes -= static_cast<long long>(*static_cast<size_t*>(block));
  free(block);
}

void* alloc_or_throw(size_t size) {
  void* p = counted_alloc(size);
  if (!p) throw std::bad_alloc();
  return p;
}

}  // namespace

namespace test {
long long live_heap_bytes() { return live_bytes.load(); }
}  // namespace test

void* operator new(size_t size) { return alloc_or_throw(size); }
void* operator new[](size_t size) { return alloc_or_throw(size); }
void* operator new(size_t size, const std::nothrow_t&) noexcept { return counted_alloc(size); }
void* operator new[](size_t size, const std::nothrow_t&) noexcept { return counted_alloc(size); }
void operator delete(void* p) noexcept { counted_free(p); }
void operator delete[](void* p) noexcept { counted_free(p); }
void operator delete(void* p, const std::nothrow_t&) noexcept { counted_free(p); }
void operator delete[](void* p, const std::nothrow_t&) noexcept { counted_free(p); }
void operator delete(void* p, size_t) noexcept { counted_free(p); }
void operator delete[](void* p, size_t) noexcept { counted_free(p); }
