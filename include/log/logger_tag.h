// LOG_TAG_STYLE 1: LOG_DEBUG(tag, format, ...). The tag is put in front of the
// format and the record goes through the usual log_args path, so the logger
// interface and the C API stay as they are. This file can be included from C or CPP part.
#ifndef LOGGER_TAG_HEADER
#define LOGGER_TAG_HEADER

#include "logger_config.h"
#include "logger_pdetect.h"
#include "logger_pdefs.h"

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

/*
 * "<tag><LOG_TAG_SEPARATOR><format>" with '%' of the tag doubled. Uses buf when
 * it fits, otherwise a malloc'ed block returned in *heap (free it); format as
 * is for a NULL or empty tag or when out of memory.
 */
static LOG_INLINE const char* logging_tagged_format(char* buf, size_t size, const char* tag, const char* format,
                                                    char** heap) {
  size_t tag_len = 0, percents = 0, sep_len = strlen(LOG_TAG_SEPARATOR), fmt_len, need, i, o = 0;
  char* out = buf;
  *heap = NULL;
  if (!format) format = "";
  if (!tag || !*tag) return format;
  for (; tag[tag_len]; tag_len++)
    if (tag[tag_len] == '%') percents++;
  fmt_len = strlen(format);
  need = tag_len + percents + sep_len + fmt_len + 1;
  if (need > size) {
    *heap = (char*)malloc(need);
    if (!*heap) return format;
    out = *heap;
  }
  for (i = 0; i < tag_len; i++) {
    out[o++] = tag[i];
    if (tag[i] == '%') out[o++] = '%';
  }
  memcpy(out + o, LOG_TAG_SEPARATOR, sep_len);
  memcpy(out + o + sep_len, format, fmt_len + 1);
  return out;
}

#if LOG_ENABLED

#if defined(LOG_CPP) && (!LOG_USE_DLL || defined(LOG_THIS_IS_DLL))
namespace logging {
namespace detail {

template <typename TLogger>
inline void log_tagged(TLogger* logger, int verb_level, void* addr, const char* function_name,
                       const char* source_file, int line_number, const char* tag, const char* format, ...) {
  char buf[256];
  char* heap;
  const char* tagged = logging_tagged_format(buf, sizeof(buf), tag, format, &heap);
  va_list args;
  va_start(args, format);
  logger->log_args(verb_level, addr, function_name, source_file, line_number, tagged, args);
  va_end(args);
  free(heap);
}

}  // namespace detail
}  // namespace logging

#define LOGOBJ_TEXT_TAGGED(logobj, v, tag, ...)                                                       \
  logging::detail::log_tagged((logobj), (v), LOG_GET_CALLER_ADDR, __FUNCTION__, __FILE__, __LINE__, \
                              (tag), __VA_ARGS__)

#else /* in-process C++ */

#include "logger_c.h"

static LOG_INLINE void __c_logger_log_tagged(void* logobj, int verb_level, void* addr, const char* function_name,
                                             const char* source_file, int line_number, const char* tag,
                                             const char* format, ...) {
  char buf[256];
  char* heap;
  const char* tagged = logging_tagged_format(buf, sizeof(buf), tag, format, &heap);
  va_list args;
  va_start(args, format);
  __c_logger_log_args(logobj, verb_level, addr, function_name, source_file, line_number, tagged, args);
  va_end(args);
  free(heap);
}

#define LOGOBJ_TEXT_TAGGED(logobj, v, tag, ...) \
  __c_logger_log_tagged((logobj), (v), LOG_GET_CALLER_ADDR, __FUNCTION__, __FILE__, __LINE__, (tag), __VA_ARGS__)

#endif /* in-process C++ */

#endif /* LOG_ENABLED */

#endif /* LOGGER_TAG_HEADER */
