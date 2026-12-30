#include "platform/platform.h"
#if TERMAGE_OS_WINDOWS
#include "platform/env.h"
#include "platform/win_internal.h"
#include <stdlib.h>
#include <string.h>

char **Platform_Environment(void) { return _environ; }

/* The CRT environment can be stale when a host uses SetEnvironmentVariable.
 * Four thread-local slots allow callers to retain up to three previous values
 * while looking up another. A value expires on the fourth subsequent lookup. */
const char *Platform_Getenv(const char *name)
{
#ifdef _MSC_VER
    static __declspec(thread) char values[4][32768];
    static __declspec(thread) unsigned int next;
#else
    static __thread char values[4][32768];
    static __thread unsigned int next;
#endif
    char *value = values[next++ % 4U];
    DWORD length;
    SetLastError(ERROR_SUCCESS);
    length = GetEnvironmentVariableA(name, value, 32768U);
    if (length >= 32768U || (length == 0 && GetLastError() != ERROR_SUCCESS))
        return NULL;
    return value;
}

char **Platform_EnvironmentSnapshot(void)
{
    LPCH block = GetEnvironmentStringsA();
    const char *entry;
    size_t count = 0, bytes = 0, index;
    char **result;
    char *copy;
    if (block == NULL)
        return NULL;
    for (entry = block; *entry != '\0'; entry += strlen(entry) + 1U)
    {
        ++count;
        bytes += strlen(entry) + 1U;
    }
    result = malloc((count + 1U) * sizeof *result + bytes);
    if (result != NULL)
    {
        copy = (char *)(result + count + 1U);
        entry = block;
        for (index = 0; index < count; ++index)
        {
            size_t length = strlen(entry) + 1U;
            result[index] = copy;
            memcpy(copy, entry, length);
            copy += length;
            entry += length;
        }
        result[count] = NULL;
    }
    FreeEnvironmentStringsA(block);
    return result;
}

void Platform_FreeEnvironmentSnapshot(char **environment) { free(environment); }
#endif
