#include "platform/platform.h"
#if TERMAGE_HAS_POSIX_COMPAT
#include "platform/env.h"
#include <stdlib.h>
#if TERMAGE_OS_MACOS
#include <crt_externs.h>
#else
extern char **environ;
#endif

char **Platform_Environment(void)
{
#if TERMAGE_OS_MACOS
    return *_NSGetEnviron();
#else
    return environ;
#endif
}

const char *Platform_Getenv(const char *name)
{
    return getenv(name);
}

char **Platform_EnvironmentSnapshot(void)
{
    return Platform_Environment();
}

void Platform_FreeEnvironmentSnapshot(char **environment)
{
    (void)environment;
}
#endif
