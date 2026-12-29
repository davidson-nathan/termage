#ifndef TERMAGE_PLATFORM_TIME_H
#define TERMAGE_PLATFORM_TIME_H
#include <stdbool.h>
#include <stdint.h>

/* Values are nanoseconds. False means unavailable or overflow; output is untouched. */
bool Platform_MonotonicNs(uint64_t *value);
bool Platform_ThreadCpuNs(uint64_t *value);
#endif
