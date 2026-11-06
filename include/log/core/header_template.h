// Record header template ("HdrFormat"), e.g. "[$(V)] $(hh):$(mm):$(ss) [$(module)!$(function)]".
// The template is parsed once into tokens; rendering a record only appends them.
// Unknown tokens and tokens without a value (no source file, unknown module, ...)
// are kept as written.
#ifndef LOGGER_CORE_HEADER_TEMPLATE_HEADER
#define LOGGER_CORE_HEADER_TEMPLATE_HEADER

#include <log/logger_verbose.h>

#include <stdio.h>
#include <string.h>
#include <time.h>

#include <string>
#include <vector>

namespace logging {
namespace detail {

/** Everything a header may refer to. */
struct record_context {
  int verb_level;
  const char* function_name;
  const char* source_file;
  int line_number;
  std::string module_path;  // full path, empty if unknown
  struct tm time;
  int millisec;
  unsigned long process_id;
  unsigned long thread_id;

  record_context()
      : verb_level(0), function_name(NULL), source_file(NULL), line_number(-1), millisec(0), process_id(0),
        thread_id(0) {
    memset(&time, 0, sizeof(time));
  }
};

inline const char* verbose_name(int verb_level) {
  switch (verb_level) {
    case logger_verbose_mute: return "MUTE";
    case logger_verbose_fatal: return "FATAL";
    case logger_verbose_error: return "ERROR";
    case logger_verbose_info: return "INFO";
    case logger_verbose_warning: return "WARNING";
    default: return "DEBUG";
  }
}

class header_template {
 public:
  header_template() {}
  explicit header_template(const std::string& format) : format_(format) { parse(); }

  const std::string& format() const { return format_; }
  bool empty() const { return format_.empty(); }

  /** Whether rendering needs record_context::module_path (resolving it costs a lookup). */
  bool uses_module() const {
    for (size_t i = 0; i < tokens_.size(); i++)
      if (tokens_[i].kind == kModuleName || tokens_[i].kind == kModulePath) return true;
    return false;
  }

  /** Whether a text may contain tokens at all. */
  static bool has_tokens(const char* text) { return text && strstr(text, "$(") != NULL; }

  std::string render(const record_context& ctx) const {
    std::string out;
    out.reserve(format_.size() + 64);
    for (size_t i = 0; i < tokens_.size(); i++) append(out, tokens_[i], ctx);
    return out;
  }

  /** One-off expansion, used for ProcessMacroInLogText. */
  static std::string render(const std::string& format, const record_context& ctx) {
    return header_template(format).render(ctx);
  }

 private:
  enum token_kind {
    kLiteral,
    kYear4, kYear2, kMonth2, kMonth, kDay2, kDay, kHour2, kHour, kMinute2, kMinute, kSecond2, kSecond,
    kMillisec3, kMillisec,
    kProcessId, kThreadId,
    kVerboseName, kVerboseValue,
    kSourceFile, kLine, kFunction,
    kModuleName, kModulePath
  };

  struct token {
    token_kind kind;
    std::string text;  // literal text, or the token as written for fallback
  };

  void parse() {
    static const struct {
      const char* name;
      token_kind kind;
    } kTokens[] = {
        {"yyyy", kYear4},        {"yy", kYear2},       {"MM", kMonth2},       {"M", kMonth},
        {"dd", kDay2},           {"d", kDay},          {"hh", kHour2},        {"h", kHour},
        {"mm", kMinute2},        {"m", kMinute},       {"ss", kSecond2},      {"s", kSecond},
        {"ttt", kMillisec3},     {"t", kMillisec},     {"PID", kProcessId},   {"TID", kThreadId},
        {"V", kVerboseName},     {"v", kVerboseValue}, {"srcfile", kSourceFile}, {"line", kLine},
        {"function", kFunction}, {"module", kModuleName}, {"MODULE", kModulePath},
    };

    std::string literal;
    size_t pos = 0;
    while (pos < format_.size()) {
      size_t open = format_.find("$(", pos);
      size_t close = open == std::string::npos ? std::string::npos : format_.find(')', open + 2);
      if (close == std::string::npos) {
        literal.append(format_, pos, std::string::npos);
        break;
      }

      literal.append(format_, pos, open - pos);
      std::string name = format_.substr(open + 2, close - open - 2);
      std::string written = format_.substr(open, close - open + 1);
      pos = close + 1;

      bool known = false;
      for (size_t i = 0; i < sizeof(kTokens) / sizeof(kTokens[0]); i++) {
        if (name != kTokens[i].name) continue;
        flush_literal(literal);
        token t;
        t.kind = kTokens[i].kind;
        t.text = written;
        tokens_.push_back(t);
        known = true;
        break;
      }
      if (!known) literal += written;
    }
    flush_literal(literal);
  }

  void flush_literal(std::string& literal) {
    if (literal.empty()) return;
    token t;
    t.kind = kLiteral;
    t.text.swap(literal);
    tokens_.push_back(t);
  }

  static void append_number(std::string& out, const char* fmt, long value) {
    char buf[32];
    snprintf(buf, sizeof(buf), fmt, value);
    out += buf;
  }

  static void append_unsigned(std::string& out, unsigned long value) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%lu", value);
    out += buf;
  }

  static void append(std::string& out, const token& t, const record_context& ctx) {
    switch (t.kind) {
      case kLiteral: out += t.text; break;
      case kYear4: append_number(out, "%.4ld", ctx.time.tm_year + 1900L); break;
      case kYear2: append_number(out, "%.2ld", (ctx.time.tm_year + 1900L) % 100); break;
      case kMonth2: append_number(out, "%.2ld", ctx.time.tm_mon + 1L); break;
      case kMonth: append_number(out, "%ld", ctx.time.tm_mon + 1L); break;
      case kDay2: append_number(out, "%.2ld", (long)ctx.time.tm_mday); break;
      case kDay: append_number(out, "%ld", (long)ctx.time.tm_mday); break;
      case kHour2: append_number(out, "%.2ld", (long)ctx.time.tm_hour); break;
      case kHour: append_number(out, "%ld", (long)ctx.time.tm_hour); break;
      case kMinute2: append_number(out, "%.2ld", (long)ctx.time.tm_min); break;
      case kMinute: append_number(out, "%ld", (long)ctx.time.tm_min); break;
      case kSecond2: append_number(out, "%.2ld", (long)ctx.time.tm_sec); break;
      case kSecond: append_number(out, "%ld", (long)ctx.time.tm_sec); break;
      case kMillisec3: append_number(out, "%.3ld", (long)ctx.millisec); break;
      case kMillisec: append_number(out, "%ld", (long)ctx.millisec); break;
      case kProcessId: append_unsigned(out, ctx.process_id); break;
      case kThreadId: append_unsigned(out, ctx.thread_id); break;
      case kVerboseName: out += verbose_name(ctx.verb_level); break;
      case kVerboseValue: append_number(out, "%ld", (long)ctx.verb_level); break;
      case kSourceFile: out += ctx.source_file ? ctx.source_file : t.text.c_str(); break;
      case kFunction: out += ctx.function_name ? ctx.function_name : t.text.c_str(); break;
      case kLine:
        if (ctx.line_number >= 0)
          append_number(out, "%ld", (long)ctx.line_number);
        else
          out += t.text;
        break;
      case kModulePath: out += ctx.module_path.empty() ? t.text : ctx.module_path; break;
      case kModuleName:
        if (ctx.module_path.empty()) {
          out += t.text;
        } else {
          size_t slash = ctx.module_path.find_last_of("\\/");
          out.append(ctx.module_path, slash == std::string::npos ? 0 : slash + 1, std::string::npos);
        }
        break;
    }
  }

  std::string format_;
  std::vector<token> tokens_;
};

}  // namespace detail
}  // namespace logging

#endif /*LOGGER_CORE_HEADER_TEMPLATE_HEADER*/
