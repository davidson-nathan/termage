#include "platform/platform.h"
#if TERMAGE_OS_WINDOWS
#include "platform/time.h"
#include "platform/win_internal.h"

bool Platform_MonotonicNs(uint64_t *value)
{
    LARGE_INTEGER counter, frequency;
    uint64_t seconds, remainder, fraction;
    if (!value || !QueryPerformanceFrequency(&frequency) || frequency.QuadPart <= 0 ||
        !QueryPerformanceCounter(&counter) || counter.QuadPart < 0) return false;
    seconds = (uint64_t)counter.QuadPart / (uint64_t)frequency.QuadPart;
    remainder = (uint64_t)counter.QuadPart % (uint64_t)frequency.QuadPart;
    /* Fraction is bounded below one second; avoid overflowing the multiplication. */
    fraction = (uint64_t)((long double)remainder * 1000000000.0L / (long double)frequency.QuadPart);
    if (seconds > (UINT64_MAX - fraction) / 1000000000ULL) return false;
    *value = seconds * 1000000000ULL + fraction;
    return true;
}

bool Platform_ThreadCpuNs(uint64_t *value)
{
    FILETIME create, exit, kernel, user;
    ULARGE_INTEGER k, u;
    if (!value || !GetThreadTimes(GetCurrentThread(), &create, &exit, &kernel, &user)) return false;
    k.LowPart = kernel.dwLowDateTime; k.HighPart = kernel.dwHighDateTime;
    u.LowPart = user.dwLowDateTime; u.HighPart = user.dwHighDateTime;
    if (k.QuadPart > UINT64_MAX - u.QuadPart || k.QuadPart + u.QuadPart > UINT64_MAX / 100) return false;
    *value = (k.QuadPart + u.QuadPart) * 100;
    return true;
}
#endif
