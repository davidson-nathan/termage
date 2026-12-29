#if !defined(_POSIX_C_SOURCE) && !defined(_GNU_SOURCE) && !defined(_DEFAULT_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#include "platform/platform.h"
#if TERMAGE_HAS_POSIX_COMPAT
#include "detect/probe.h"
#include "platform/time.h"
#include "detect/termios_util.h"
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <time.h>
#include <unistd.h>

/* Drain late replies briefly without extending the original deadline. */
static const int k_probeDrainGraceMs = 50;
static bool Probe_Clock(struct timespec *out)
{
    if (out == NULL)
    {
        return false;
    }

    uint64_t ns;
    if (!Platform_MonotonicNs(&ns))
        return false;
    out->tv_sec = (time_t)(ns / 1000000000ULL);
    out->tv_nsec = (long)(ns % 1000000000ULL);
    return true;
}

static struct timespec Probe_Deadline(const struct timespec *start, int timeoutMs)
{
    struct timespec deadline = *start;
    time_t seconds = (time_t)(timeoutMs / 1000);
    long nanoseconds = (long)(timeoutMs % 1000) * 1000000L;

    deadline.tv_sec += seconds;
    deadline.tv_nsec += nanoseconds;

    if (deadline.tv_nsec >= 1000000000L)
    {
        deadline.tv_sec += 1;
        deadline.tv_nsec -= 1000000000L;
    }

    return deadline;
}

static int Probe_RemainingMs(const struct timespec *now, const struct timespec *deadline)
{
    int64_t seconds;
    int64_t nanoseconds;
    int64_t milliseconds;

    if (now->tv_sec > deadline->tv_sec ||
        (now->tv_sec == deadline->tv_sec && now->tv_nsec >= deadline->tv_nsec))
    {
        return 0;
    }

    seconds = (int64_t)(deadline->tv_sec - now->tv_sec);
    nanoseconds = (int64_t)(deadline->tv_nsec - now->tv_nsec);

    if (nanoseconds < 0)
    {
        seconds -= 1;
        nanoseconds += 1000000000LL;
    }

    milliseconds = seconds * 1000LL + nanoseconds / 1000000LL;

    if (milliseconds > INT_MAX)
    {
        return INT_MAX;
    }

    return (int)milliseconds;
}

static bool Probe_BeforeDeadline(const struct timespec *now, const struct timespec *deadline)
{
    return now->tv_sec < deadline->tv_sec ||
           (now->tv_sec == deadline->tv_sec && now->tv_nsec < deadline->tv_nsec);
}

static termage_status Probe_ReadAvailable(Context *ctx, int fd, const struct timespec *deadline,
                                          bool *sawEnd)
{
    uint8_t data[4096];

    *sawEnd = false;

    for (;;)
    {
        struct timespec now;

        if (!Probe_Clock(&now))
        {
            return TERMAGE_STATUS_IO;
        }

        if (!Probe_BeforeDeadline(&now, deadline))
        {
            return TERMAGE_STATUS_OK;
        }

        {
            ssize_t count = read(fd, data, sizeof data);

            if (count > 0)
            {
                if (Probe_Feed(ctx, data, (size_t)count) != TERMAGE_STATUS_OK)
                    return TERMAGE_STATUS_OUT_OF_MEMORY;
                /* Keep reading while the kernel still has bytes so a completing
                 * chunk cannot leave a trailing reply unread in the same
                 * burst. The caller decides when to stop polling for more. */
                continue;
            }

            if (count == 0)
            {
                *sawEnd = true;
                return TERMAGE_STATUS_OK;
            }

            if (errno == EINTR)
            {
                continue;
            }

            if (errno == EAGAIN || errno == EWOULDBLOCK)
            {
                return TERMAGE_STATUS_OK;
            }

            return TERMAGE_STATUS_IO;
        }
    }
}

termage_status Probe_Run(Context *ctx, int fd)
{
    struct timespec start;
    struct timespec deadline;
    int originalFlags;
    int previousWriteFd;
    bool flagsChanged;
    bool useProbeFd;
    termage_status status;

    if (ctx == NULL || fd < 0)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    if (isatty(fd) == 0)
    {
        return TERMAGE_STATUS_UNSUPPORTED;
    }

    previousWriteFd = ctx->writeFd;
    useProbeFd = ctx->writeFn == NULL && ctx->writeFd < 0;

    if (useProbeFd)
    {
        ctx->writeFd = fd;
    }

    status = Probe_Begin(ctx);
    ctx->writeFd = previousWriteFd;

    if (status != TERMAGE_STATUS_OK)
    {
        return status;
    }

    originalFlags = fcntl(fd, F_GETFL);

    if (originalFlags < 0)
    {
        (void)Probe_End(ctx);
        return TERMAGE_STATUS_IO;
    }

    flagsChanged = false;

    if ((originalFlags & O_NONBLOCK) == 0 && fcntl(fd, F_SETFL, originalFlags | O_NONBLOCK) != 0)
    {
        (void)Probe_End(ctx);
        return TERMAGE_STATUS_IO;
    }

    if ((originalFlags & O_NONBLOCK) == 0)
    {
        flagsChanged = true;
    }

    if (!Probe_Clock(&start))
    {
        (void)Probe_End(ctx);

        if (flagsChanged)
        {
            (void)fcntl(fd, F_SETFL, originalFlags);
        }

        return TERMAGE_STATUS_IO;
    }

    deadline = Probe_Deadline(&start, ctx->probeTimeoutMs);

    {
        bool earlyComplete = false;

        for (;;)
        {
            struct timespec now;
            struct pollfd pollFd;
            int timeout;
            int pollStatus;
            bool sawEnd;

            if (!Probe_Clock(&now))
            {
                status = TERMAGE_STATUS_IO;
                break;
            }

            timeout = Probe_RemainingMs(&now, &deadline);

            if (timeout == 0 && (now.tv_sec > deadline.tv_sec || (now.tv_sec == deadline.tv_sec &&
                                                                  now.tv_nsec >= deadline.tv_nsec)))
            {
                status = TERMAGE_STATUS_OK;
                break;
            }

            pollFd.fd = fd;
            pollFd.events = POLLIN;
            pollFd.revents = 0;
            pollStatus = poll(&pollFd, 1u, timeout);

            if (pollStatus < 0)
            {
                if (errno == EINTR)
                {
                    continue;
                }

                status = TERMAGE_STATUS_IO;
                break;
            }

            if (pollStatus == 0)
            {
                status = TERMAGE_STATUS_OK;
                break;
            }

            if ((pollFd.revents & (POLLIN | POLLHUP | POLLERR | POLLNVAL)) != 0)
            {
                status = Probe_ReadAvailable(ctx, fd, &deadline, &sawEnd);

                if (status != TERMAGE_STATUS_OK || sawEnd || Probe_IsComplete(ctx))
                {
                    if (status == TERMAGE_STATUS_OK && !sawEnd && Probe_IsComplete(ctx))
                    {
                        earlyComplete = true;
                    }

                    break;
                }
            }
        }

        /* FULL / Tier B sent the Kitty graphics query; adaptive early-exit may
         * return before a delayed Kitty graphics (or grid/window) reply
         * arrives. Drain briefly
         * so late replies upgrade detection and leave the pty empty. One grace
         * window from drain start (also capped by the original deadline). */
        if (status == TERMAGE_STATUS_OK && earlyComplete && ctx->probeActive != 0 &&
            ((unsigned)(ctx->probeQueryMask == 0 ? PROBE_QUERY_ALL : ctx->probeQueryMask) & (unsigned)PROBE_QUERY_KITTY_GRAPHICS) != 0u)
        {
            struct timespec drainStart;
            struct timespec drainDeadline;

            if (!Probe_Clock(&drainStart))
            {
                status = TERMAGE_STATUS_IO;
            }
            else
            {
                drainDeadline = Probe_Deadline(&drainStart, k_probeDrainGraceMs);

                /* Never extend past the original probe deadline. */
                if (drainDeadline.tv_sec > deadline.tv_sec ||
                    (drainDeadline.tv_sec == deadline.tv_sec &&
                     drainDeadline.tv_nsec > deadline.tv_nsec))
                {
                    drainDeadline = deadline;
                }

                for (;;)
                {
                    struct timespec now;
                    struct pollfd pollFd;
                    int timeout;
                    int pollStatus;
                    bool sawEnd;

                    if (!Probe_Clock(&now))
                    {
                        status = TERMAGE_STATUS_IO;
                        break;
                    }

                    timeout = Probe_RemainingMs(&now, &drainDeadline);

                    if (timeout == 0)
                    {
                        break;
                    }

                    pollFd.fd = fd;
                    pollFd.events = POLLIN;
                    pollFd.revents = 0;
                    pollStatus = poll(&pollFd, 1u, timeout);

                    if (pollStatus < 0)
                    {
                        if (errno == EINTR)
                        {
                            continue;
                        }

                        status = TERMAGE_STATUS_IO;
                        break;
                    }

                    if (pollStatus == 0)
                    {
                        break;
                    }

                    if ((pollFd.revents & (POLLIN | POLLHUP | POLLERR | POLLNVAL)) == 0)
                    {
                        break;
                    }

                    status = Probe_ReadAvailable(ctx, fd, &deadline, &sawEnd);

                    if (status != TERMAGE_STATUS_OK || sawEnd)
                    {
                        break;
                    }
                }
            }
        }
    }

    if (ctx->probeActive != 0)
    {
        termage_status endStatus = Probe_End(ctx);

        if (status == TERMAGE_STATUS_OK && endStatus != TERMAGE_STATUS_OK)
        {
            status = endStatus;
        }
    }

    if (flagsChanged)
    {
        (void)fcntl(fd, F_SETFL, originalFlags);
    }

    return status;
}

bool Probe_RunRaw(Context *ctx, int fd)
{
    TermiosSaved saved;
    if (!Termios_SaveRaw(fd, &saved))
        return false;
    (void)Probe_Run(ctx, fd);
    Termios_Restore(fd, &saved);
    return true;
}
#endif
