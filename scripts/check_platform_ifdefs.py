#!/usr/bin/env python3
"""Fails if headers outside include/log/platform/ test platform macros.

Platform specific code lives in include/log/platform/; the rest of the logger
calls the functions declared in platform/api.h. Headers that define the
configuration or detect the platform are allowed to look at it.
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
INCLUDE = ROOT / "include" / "log"

ALLOWED = {
    "logger_pdetect.h",            # platform detection, forwards to platform/detect.h
    "logger_pdefs.h",              # export/calling convention macros
    "logger_cfgcheck.h",           # configuration consistency checks
    "logger_config.h",             # per-platform configuration defaults
    "logger_get_caller_addr.h",    # compiler intrinsics
    "detail/logger_mt.h",          # frozen ABI of the shared mutex
    "win32_dll_entrypoint.hpp",    # Windows-only DllMain helper
}

PLATFORM_MACRO = re.compile(
    r"\b(LOG_PLATFORM_\w+|LOG_HAVE_\w+|_WIN32|_WIN64|__APPLE__|__linux__|__ANDROID__|"
    r"__unix__|__FreeBSD__|__CYGWIN__|__MINGW32__|TARGET_OS_\w+)\b")
CONDITIONAL = re.compile(r"^\s*#\s*(if|ifdef|ifndef|elif)\b(.*)")


def main():
    problems = []
    for path in sorted(INCLUDE.rglob("*")):
        if path.suffix not in (".h", ".hpp", ".c", ".cc", ".inl"):
            continue
        rel = path.relative_to(INCLUDE).as_posix()
        if rel.startswith("platform/") or rel in ALLOWED:
            continue
        for number, line in enumerate(path.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
            match = CONDITIONAL.match(line)
            if match and PLATFORM_MACRO.search(match.group(2)):
                problems.append("include/log/%s:%d: %s" % (rel, number, line.strip()))

    if problems:
        print("Platform conditionals outside include/log/platform/:")
        print("\n".join(problems))
        print("Move the code into a platform backend and call it through platform/api.h.")
        return 1
    print("platform ifdef check: ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
