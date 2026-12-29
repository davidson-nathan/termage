#include "platform/platform.h"
#if TERMAGE_OS_WINDOWS
#include "detect/probe.h"

/* Console input belongs to the host. Only explicitly host-fed probes are supported. */
termage_status Probe_Run(Context *ctx, int fd)
{
    (void)ctx; (void)fd;
    return TERMAGE_STATUS_UNSUPPORTED;
}
bool Probe_RunRaw(Context *ctx, int fd)
{
    (void)ctx; (void)fd;
    return false;
}
#endif
