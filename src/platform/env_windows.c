#include "platform/platform.h"
#if TERMAGE_OS_WINDOWS
#include "platform/env.h"
#include <stdlib.h>

char **Platform_Environment(void) { return _environ; }
const char *Platform_Getenv(const char *name) { return getenv(name); }
#endif
