#ifndef TERMAGE_PLATFORM_H
#define TERMAGE_PLATFORM_H

#define TERMAGE_OS_WINDOWS 0
#define TERMAGE_OS_LINUX 0
#define TERMAGE_OS_MACOS 0
#define TERMAGE_OS_UNIX_GENERIC 0
#define TERMAGE_TARGET_EMSCRIPTEN 0
#if defined(__EMSCRIPTEN__)
#undef TERMAGE_TARGET_EMSCRIPTEN
#define TERMAGE_TARGET_EMSCRIPTEN 1
#elif defined(_WIN32)
#undef TERMAGE_OS_WINDOWS
#define TERMAGE_OS_WINDOWS 1
#elif defined(__APPLE__)
#include <TargetConditionals.h>
#if !TARGET_OS_OSX || TARGET_OS_MACCATALYST
#error "Termage supports macOS, not other Apple targets"
#endif
#undef TERMAGE_OS_MACOS
#define TERMAGE_OS_MACOS 1
#elif defined(TERMAGE_TEST_GENERIC) && defined(__linux__) && !defined(__ANDROID__)
/* Compile-only portability checks on Linux. Never enabled by normal builds. */
#undef TERMAGE_OS_UNIX_GENERIC
#define TERMAGE_OS_UNIX_GENERIC 1
#elif defined(__linux__) && !defined(__ANDROID__)
#undef TERMAGE_OS_LINUX
#define TERMAGE_OS_LINUX 1
#elif (defined(__unix__) || defined(__unix) || defined(__QNX__)) && !defined(__ANDROID__) && !defined(__CYGWIN__) && !defined(__MSYS__)
#undef TERMAGE_OS_UNIX_GENERIC
#define TERMAGE_OS_UNIX_GENERIC 1
#else
#error "Unsupported Termage operating system"
#endif

#define TERMAGE_OS_POSIX (TERMAGE_OS_LINUX || TERMAGE_OS_MACOS || TERMAGE_OS_UNIX_GENERIC)
/* Standalone generic builds opt into extensions only after checking the SDK. */
#ifndef TERMAGE_UNIX_WINSIZE
#define TERMAGE_UNIX_WINSIZE 0
#endif
#ifndef TERMAGE_UNIX_WINSIZE_PIXELS
#define TERMAGE_UNIX_WINSIZE_PIXELS 0
#endif
#ifndef TERMAGE_UNIX_CURSOR_QUERY
#define TERMAGE_UNIX_CURSOR_QUERY 0
#endif
#ifndef TERMAGE_UNIX_STAT_TIM
#define TERMAGE_UNIX_STAT_TIM 0
#endif
/* Emscripten provides the POSIX compatibility APIs used by the browser build. */
#define TERMAGE_HAS_POSIX_COMPAT (TERMAGE_OS_POSIX || TERMAGE_TARGET_EMSCRIPTEN)
#if TERMAGE_OS_WINDOWS + TERMAGE_OS_LINUX + TERMAGE_OS_MACOS + TERMAGE_OS_UNIX_GENERIC + TERMAGE_TARGET_EMSCRIPTEN != 1
#error "Exactly one Termage target must be selected"
#endif
#endif
