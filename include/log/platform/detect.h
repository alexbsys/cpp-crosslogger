// Platform, CPU and compiler detection.
//
// This is the only header that inspects compiler-provided platform macros
// (_WIN32, __linux__, __APPLE__, ...). Everything else in the library uses the
// LOG_PLATFORM_* / LOG_CPU_* / LOG_COMPILER_* macros defined here, and only the
// files under include/log/platform/ are allowed to branch on them.
//
// Platform macros:
//   LOG_PLATFORM_WINDOWS                  Win32/Win64 (MSVC, MinGW, clang-cl)
//   LOG_PLATFORM_POSIX_BASED              any POSIX system below
//     LOG_PLATFORM_LINUX                  Linux, including Android
//     LOG_PLATFORM_ANDROID                Android (bionic)
//     LOG_PLATFORM_MUSL                   Linux with musl libc
//     LOG_PLATFORM_MAC                    any Apple OS
//       LOG_PLATFORM_MACOSX               macOS
//       LOG_PLATFORM_IOS                  iOS, also defines LOG_PLATFORM_IPHONE
//       LOG_PLATFORM_IPHONE_SIMULATOR     iOS simulator
//     LOG_PLATFORM_CYGWIN                 Cygwin
//     LOG_PLATFORM_UNIX                   other unices (BSD family, ...)
//       LOG_PLATFORM_BSD, LOG_PLATFORM_FREEBSD, LOG_PLATFORM_NETBSD, LOG_PLATFORM_DRAGONFLYBSD
//     LOG_PLATFORM_SOLARIS                Solaris / illumos
//   LOG_PLATFORM_32BIT / LOG_PLATFORM_64BIT

#ifndef LOGGER_PLATFORM_DETECT_HEADER
#define LOGGER_PLATFORM_DETECT_HEADER

#ifdef __cplusplus
#define LOG_CPP
#else
#define LOG_PUREC
#endif /*__cplusplus*/

//////////////////// Platform detection //////////////////////

#if defined(unix) || defined(__unix__) || defined(__unix)
#define LOG_PLATFORM_POSIX_BASED

#if defined(__CYGWIN__) && !defined(_WIN32)
#define LOG_PLATFORM_CYGWIN
#endif

#if !defined(__linux__) && !defined(__linux) && !defined(linux) && !defined(__sun__) && \
    !defined(__sun) && !defined(__CYGWIN__) && !defined(__APPLE__) && !defined(_WIN32)
#define LOG_PLATFORM_UNIX
#include <sys/param.h>

#if defined(BSD)
#define LOG_PLATFORM_BSD
#endif

#if defined(__FreeBSD__)
#define LOG_PLATFORM_FREEBSD
#endif

#if defined(__NetBSD__)
#define LOG_PLATFORM_NETBSD
#endif

#if defined(__DragonFly__)
#define LOG_PLATFORM_DRAGONFLYBSD
#endif

#endif  // not linux, not solaris, not cygwin, not apple, not windows

#endif  // defined(unix) || defined(__unix__) || defined(__unix)

#if !defined(LOG_PLATFORM_UNIX) && defined(LOG_PLATFORM_POSIX_BASED)
#if defined(__linux__) || defined(__linux) || defined(__gnu_linux) || defined(linux)
#define LOG_PLATFORM_LINUX
#endif
#endif

// Apple platforms
#if defined(__APPLE__) && defined(__MACH__)
#if !defined(LOG_PLATFORM_POSIX_BASED)
#define LOG_PLATFORM_POSIX_BASED
#endif

#define LOG_PLATFORM_MAC

#include <TargetConditionals.h>
#if TARGET_IPHONE_SIMULATOR == 1
#define LOG_PLATFORM_IPHONE
#define LOG_PLATFORM_IPHONE_SIMULATOR
#elif TARGET_OS_IPHONE == 1
#define LOG_PLATFORM_IPHONE
#elif TARGET_OS_MAC == 1
#define LOG_PLATFORM_MACOSX
#endif

#if defined(LOG_PLATFORM_IPHONE)
#define LOG_PLATFORM_IOS
#endif

#endif  // defined(__APPLE__) && defined(__MACH__)

// Sun based platforms
#if defined(LOG_PLATFORM_POSIX_BASED) && \
    (defined(__sun__) || defined(__sun) || defined(__SunOS) || defined(sun))
#define LOG_PLATFORM_SOLARIS
#endif

// Windows
#ifdef _WIN32
#if defined(LOG_PLATFORM_POSIX_BASED)
#undef LOG_PLATFORM_POSIX_BASED  // can be set when CYGWIN gcc targets native Windows
#endif

#undef LOG_PLATFORM_CYGWIN
#undef LOG_PLATFORM_UNIX

#define LOG_PLATFORM_WINDOWS 1
#endif  //_WIN32

// Android
#if defined(__ANDROID__) && !defined(LOG_PLATFORM_ANDROID)
#define LOG_PLATFORM_ANDROID 1
#endif

// musl does not identify itself; it is the Linux libc that is neither glibc nor bionic.
#if defined(LOG_PLATFORM_LINUX) && !defined(LOG_PLATFORM_ANDROID)
#include <features.h>
#if !defined(__GLIBC__)
#define LOG_PLATFORM_MUSL 1
#endif
#endif

/* CPU detection section */

#undef LOG_CPU_DETECTED

/* Intel amd64 */
#if defined(_AMD64_) || defined(__amd64__) || defined(__amd64) || defined(__x86_64) || \
    defined(_M_AMD64) || defined(__x86_64__)
#define LOG_PLATFORM_64BIT
#define LOG_CPU_INTEL
#define LOG_CPUARCH_IA32
#define LOG_CPU_ARCH IA32
#define LOG_CPU_DETECTED 1
#endif

/* Intel Itanium IA-64 */
#if (defined(__ia64__) || defined(_IA64) || defined(__IA64__) || defined(__ia64) || \
     defined(_M_IA64) || defined(__itanium__)) &&                                   \
    !defined(LOG_CPU_DETECTED)
#define LOG_PLATFORM_64BIT
#define LOG_CPU_INTEL
#define LOG_CPUARCH_IA64
#define LOG_CPU_ARCH IA64
#define LOG_CPU_DETECTED 1
#endif

/* MIPS */
#if (defined(__mips__) || defined(mips) || defined(__mips) || defined(__MIPS__)) && \
    !defined(LOG_CPU_DETECTED)
#define LOG_PLATFORM_32BIT
#define LOG_CPU_MIPS
#define LOG_CPUARCH_MIPS
#define LOG_CPU_ARCH MIPS
#define LOG_CPU_DETECTED 1
#endif

/* PowerPC */
#if (defined(__powerpc) || defined(__powerpc__) || defined(__POWERPC__) || defined(__powerpc64__) || \
     defined(__ppc__) || defined(__ppc64__) || defined(__PPC__) || defined(__PPC64__) ||              \
     defined(_ARCH_PPC) || defined(_ARCH_PPC64) || defined(_M_PPC)) &&                                \
    !defined(LOG_CPU_DETECTED)
#define LOG_CPU_POWERPC
#define LOG_CPUARCH_POWERPC
#define LOG_CPU_ARCH POWERPC

#if defined(_ARCH_PPC64) || defined(__powerpc64__) || defined(__ppc64__) || defined(__PPC64__)
#define LOG_PLATFORM_64BIT
#else
#define LOG_PLATFORM_32BIT
#endif

#define LOG_CPU_DETECTED 1
#endif

/* TMS320 */
#if (defined(_TMS320C2XX) || defined(__TMS320C2000__) || defined(_TMS320C5X) || \
     defined(__TMS320C55X__) || defined(_TMS320C6X) || defined(__TMS320C6X__)) && \
    !defined(LOG_CPU_DETECTED)
#define LOG_CPU_TMS320
#define LOG_CPUARCH_TMS320
#define LOG_CPU_ARCH TMS320
#define LOG_PLATFORM_32BIT
#define LOG_CPU_DETECTED 1
#endif

/* ARM */
#if (defined(_M_ARM) || defined(_M_ARM64) || defined(__ARM_ARCH) || defined(__thumb__) ||       \
     defined(__TARGET_ARCH_ARM) || defined(__TARGET_ARCH_THUMB) || defined(_ARM) ||              \
     defined(_M_ARMT) || defined(__arm) || defined(__aarch64__)) &&                              \
    !defined(LOG_CPU_DETECTED)

#define LOG_CPU_ARM

#if defined(__ARM_ARCH_3__)
#define LOG_CPU_ARCH ARM3
#define LOG_CPUARCH_ARM3
#endif

#if defined(__ARM_ARCH_3M__)
#define LOG_CPU_ARCH ARM3M
#define LOG_CPUARCH_ARM3M
#endif

#if defined(__ARM_ARCH_5__) || (defined(_M_ARM) && _M_ARM == 5)
#define LOG_CPU_ARCH ARM5
#define LOG_CPUARCH_ARM5
#endif

#if defined(__ARM_ARCH_5E__)
#define LOG_CPU_ARCH ARM5E
#define LOG_CPUARCH_ARM5E
#endif

#if defined(__ARM_ARCH_6__) || defined(__ARM_ARCH_6J__) || defined(__ARM_ARCH_6K__) || \
    defined(__ARM_ARCH_6Z__) || defined(__ARM_ARCH_6ZK__) || (defined(_M_ARM) && _M_ARM == 6)
#define LOG_CPU_ARCH ARM6
#define LOG_CPUARCH_ARM6
#endif

#if defined(__ARM_ARCH_7__) || defined(__ARM_ARCH_7A__) || defined(__ARM_ARCH_7R__) || \
    defined(__ARM_ARCH_7M__) || defined(__ARM_ARCH_7S__) || (defined(_M_ARM) && _M_ARM == 7)
#define LOG_CPU_ARCH ARM7
#define LOG_CPUARCH_ARM7
#endif

/* ARM64 */
#if defined(__aarch64__) || defined(__ARM_ARCH_ISA_A64) || defined(_M_ARM64)
#define LOG_PLATFORM_64BIT
#define LOG_CPU_DETECTED 1
#endif

/* ARM32 */
#if !defined(LOG_CPU_DETECTED)
#define LOG_PLATFORM_32BIT
#define LOG_CPU_DETECTED 1
#endif
#endif /* ARM */

/* Alpha */
#if (defined(__alpha__) || defined(__alpha) || defined(_M_ALPHA)) && !defined(LOG_CPU_DETECTED)

#if defined(__alpha_ev4__)
#define LOG_CPU_ARCH ALPHAEV4
#define LOG_CPUARCH_ALPHAEV4
#endif

#if defined(__alpha_ev5__)
#define LOG_CPU_ARCH ALPHAEV5
#define LOG_CPUARCH_ALPHAEV5
#endif

#if defined(__alpha_ev6__)
#define LOG_CPU_ARCH ALPHAEV6
#define LOG_CPUARCH_ALPHAEV6
#endif

#define LOG_PLATFORM_32BIT
#define LOG_CPU_ALPHA
#define LOG_CPU_DETECTED 1
#endif /* Alpha */

/* Intel x86 */
#if (defined(__386__) || defined(_M_I386) || defined(__i386) || defined(_M_IX86) || defined(_X86_) || \
     defined(__I86__) || defined(__X86__) || defined(__i686__) || defined(__i586__) ||                 \
     defined(__i486__)) &&                                                                             \
    !defined(LOG_CPU_DETECTED)
#define LOG_CPU_ARCH IA32
#define LOG_CPUARCH_IA32
#define LOG_CPU_INTEL
#define LOG_PLATFORM_32BIT
#define LOG_CPU_DETECTED 1
#endif

/* Unknown CPU: derive the word size from the pointer size */
#if !defined(LOG_PLATFORM_32BIT) && !defined(LOG_PLATFORM_64BIT)
#if defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ == 8
#define LOG_PLATFORM_64BIT
#else
#define LOG_PLATFORM_32BIT
#endif
#endif

////////////////// Compiler detection ////////////////////

#ifdef _MSC_VER
#define LOG_COMPILER_MSVC
#endif

#ifdef __GNUC__
#define LOG_COMPILER_GCC
#endif

#ifdef __IBMCPP__
#define LOG_COMPILER_IBM
#endif

#if defined(__ICC) || defined(__INTEL_COMPILER)
#define LOG_COMPILER_ICC
#endif

#if defined(__SUNPRO_CC) || defined(__SUNPRO_C)
#define LOG_COMPILER_SOLARIS
#endif

#if defined(__MINGW32__) || defined(__MINGW64__)
#define LOG_COMPILER_MINGW
#endif

#if defined(__clang__)
#define LOG_COMPILER_CLANG
#endif

#if defined(__xlc__)
#define LOG_COMPILER_XLC
#endif

#if defined(LOG_COMPILER_GCC) || defined(LOG_COMPILER_CLANG) || defined(LOG_COMPILER_XLC)
#define LOG_COMPILER_GCC_COMPAT
#endif

#ifdef LOG_CPP
#if __cplusplus >= 201103L || (defined(_MSC_VER) && _MSC_VER >= 1900)
#define LOG_CPP_X11 1
#else
#define LOG_CPP_X11 0
#endif
#endif /*LOG_CPP*/

//////////// POSIX feature configuration //////////////

#ifdef LOG_PLATFORM_POSIX_BASED

#if !defined(LOG_USE_CONFIG_H) || !LOG_USE_CONFIG_H

// Defaults when autoconf is not used
#define LOG_HAVE_UNISTD_H
#define LOG_HAVE_SYS_SYSCALL_H
#define LOG_HAVE_SYS_UTSNAME_H
#define LOG_HAVE_PWD_H
#define LOG_HAVE_PTHREAD
#define LOG_HAVE_SYS_MMAN_H

#ifndef LOG_PLATFORM_MAC
#define LOG_HAVE_SYS_SYSINFO_H
#endif

#ifdef LOG_PLATFORM_CYGWIN
#undef LOG_HAVE_SYS_SYSCALL_H
#endif

#else  // LOG_USE_CONFIG_H

#ifdef HAVE_UNISTD_H
#define LOG_HAVE_UNISTD_H
#endif

#ifdef HAVE_SYS_SYSCALL_H
#define LOG_HAVE_SYS_SYSCALL_H
#endif

#ifdef HAVE_SYS_UTSNAME_H
#define LOG_HAVE_SYS_UTSNAME_H
#endif

#ifdef HAVE_PWD_H
#define LOG_HAVE_PWD_H
#endif

#ifdef HAVE_PTHREAD
#define LOG_HAVE_PTHREAD
#endif

#ifdef HAVE_SYS_MMAN_H
#define LOG_HAVE_SYS_MMAN_H
#endif

#ifdef HAVE_SYS_SYSINFO_H
#define LOG_HAVE_SYS_SYSINFO_H
#endif

#endif  // LOG_USE_CONFIG_H

#endif  // LOG_PLATFORM_POSIX_BASED

#if (!defined(LOG_PLATFORM_WINDOWS) && !defined(LOG_PLATFORM_POSIX_BASED)) || \
    (defined(LOG_PLATFORM_WINDOWS) && defined(LOG_PLATFORM_POSIX_BASED))
#error "Unsupported platform detected"
#endif

// Marks internal helpers that may stay unused in some configurations.
#if defined(__GNUC__) || defined(__clang__)
#define LOG_INTERNAL_USED __attribute__((used))
#elif defined(_MSC_VER)
#define LOG_INTERNAL_USED __pragma(warning(suppress : 4505 4514))
#else
#define LOG_INTERNAL_USED
#endif

// Symbols that must stay private to the binary (exe, dll, so) they are compiled into.
// Without it ELF symbol interposition would merge the per-module logger state of all
// shared objects into one.
#if defined(LOG_PLATFORM_WINDOWS) || defined(LOG_PLATFORM_CYGWIN)
#define LOG_MODULE_LOCAL
#elif defined(__GNUC__) || defined(__clang__)
#define LOG_MODULE_LOCAL __attribute__((visibility("hidden")))
#else
#define LOG_MODULE_LOCAL
#endif

// Internal C++ code lives in an inline namespace named after the implementation
// version. Binaries built against different logger versions can be loaded into one
// process; the version in the mangled names keeps their inline functions from
// replacing each other.
#ifndef LOG_ABI_NAMESPACE
#define LOG_ABI_NAMESPACE crosslogger_v3
#endif

#endif /*LOGGER_PLATFORM_DETECT_HEADER*/
