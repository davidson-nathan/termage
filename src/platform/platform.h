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
#elif defined(__linux__) && !defined(__ANDROID__)
#undef TERMAGE_OS_LINUX
#define TERMAGE_OS_LINUX 1
#else
#error "Unsupported Termage operating system"
#endif

#if TERMAGE_OS_WINDOWS
#error "Native Windows support is not enabled"
#endif

#define TERMAGE_OS_POSIX (TERMAGE_OS_LINUX || TERMAGE_OS_MACOS)
/* Emscripten provides the POSIX compatibility APIs used by the browser build. */
#define TERMAGE_HAS_POSIX_COMPAT (TERMAGE_OS_POSIX || TERMAGE_TARGET_EMSCRIPTEN)
#if TERMAGE_OS_WINDOWS + TERMAGE_OS_LINUX + TERMAGE_OS_MACOS + TERMAGE_OS_UNIX_GENERIC + TERMAGE_TARGET_EMSCRIPTEN != 1
#error "Exactly one Termage target must be selected"
#endif
#endif
