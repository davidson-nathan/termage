#ifndef TERMAGE_PLATFORM_ENV_H
#define TERMAGE_PLATFORM_ENV_H
/* Borrow the process environment. Its lifetime follows the host C runtime. */
char **Platform_Environment(void);
const char *Platform_Getenv(const char *name);
#endif
