#if !defined(_POSIX_C_SOURCE) && !defined(_GNU_SOURCE) && !defined(_DEFAULT_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#include "platform/platform.h"
#if TERMAGE_HAS_POSIX_COMPAT
#include "platform/time.h"
#include <time.h>

static bool Platform_ClockNs(clockid_t clock, uint64_t *value)
{
    struct timespec now;
    if (value == NULL || clock_gettime(clock, &now) != 0 || now.tv_sec < 0 ||
        (uint64_t)now.tv_sec > (UINT64_MAX - (uint64_t)now.tv_nsec) / 1000000000ULL)
        return false;
    *value = (uint64_t)now.tv_sec * 1000000000ULL + (uint64_t)now.tv_nsec;
    return true;
}

bool Platform_MonotonicNs(uint64_t *value)
{
    return Platform_ClockNs(CLOCK_MONOTONIC, value);
}

bool Platform_ThreadCpuNs(uint64_t *value)
{
#if defined(CLOCK_THREAD_CPUTIME_ID) && (!defined(TERMAGE_HAS_THREAD_CPU_CLOCK) || TERMAGE_HAS_THREAD_CPU_CLOCK)
    return Platform_ClockNs(CLOCK_THREAD_CPUTIME_ID, value);
#else
    (void)value;
    return false;
#endif
}
#endif
