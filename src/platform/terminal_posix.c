#if !defined(_POSIX_C_SOURCE) && !defined(_GNU_SOURCE) && !defined(_DEFAULT_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#include "platform/platform.h"
#if TERMAGE_HAS_POSIX_COMPAT
#include "platform/terminal.h"
#include "platform/time.h"
#include "core/core.h"
#include "detect/resp_parser.h"
#include "detect/termios_util.h"
#include "detect/probe.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#if !TERMAGE_OS_UNIX_GENERIC || TERMAGE_UNIX_WINSIZE
#include <sys/ioctl.h>
#endif
#include <time.h>
#include <unistd.h>

bool Platform_ConsoleReady(int fd)
{
    (void)fd;
    return true;
}

bool Platform_IsTty(int fd)
{
    return fd >= 0 && isatty(fd) != 0;
}

bool Platform_Window(int fd, PlatformWindow *window)
{
#if !TERMAGE_OS_UNIX_GENERIC || TERMAGE_UNIX_WINSIZE
    struct winsize size;
    if (window == NULL || fd < 0 || ioctl(fd, TIOCGWINSZ, &size) != 0)
        return false;
    window->cols = size.ws_col;
    window->rows = size.ws_row;
    window->pixelWidth = 0;
    window->pixelHeight = 0;
#if !TERMAGE_OS_UNIX_GENERIC || TERMAGE_UNIX_WINSIZE_PIXELS
    window->pixelWidth = size.ws_xpixel;
    window->pixelHeight = size.ws_ypixel;
#endif
    return true;
#else
    (void)fd;
    (void)window;
    return false;
#endif
}

#if !TERMAGE_OS_UNIX_GENERIC || TERMAGE_UNIX_CURSOR_QUERY
static bool Terminal_Clock(struct timespec *out)
{
    uint64_t ns;
    if (!Platform_MonotonicNs(&ns))
        return false;
    out->tv_sec = (time_t)(ns / 1000000000ULL);
    out->tv_nsec = (long)(ns % 1000000000ULL);
    return true;
}

static int Sixel_RemainingMs(const struct timespec *now, const struct timespec *deadline)
{
    int64_t seconds;
    int64_t nanoseconds;
    int64_t milliseconds;

    if (now->tv_sec > deadline->tv_sec
        || (now->tv_sec == deadline->tv_sec && now->tv_nsec >= deadline->tv_nsec))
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
    return milliseconds > 50LL ? 50 : (int)milliseconds;
}

static bool Sixel_WriteQuery(int fd)
{
    static const char query[] = "\x1b[6n";
    size_t offset = 0u;

    while (offset < sizeof query - 1u)
    {
        ssize_t written = write(fd, query + offset, (sizeof query - 1u) - offset);

        if (written > 0)
        {
            offset += (size_t)written;
        }
        else if (written < 0 && errno == EINTR)
        {
            continue;
        }
        else
        {
            return false;
        }
    }

    return true;
}

static int Sixel_OpenQueryFd(const Context *context)
{
    int flags;
    int accessMode;
    int queryFd;
    char *writeTty = NULL;
    char *queryTty = NULL;
    long nameLimit;
    size_t nameSize;

    if (context == NULL || context->writeFn != NULL || context->writeFd < 0
        || isatty(context->writeFd) == 0)
    {
        return -1;
    }

    flags = fcntl(context->writeFd, F_GETFL);

    if (flags < 0)
    {
        return -1;
    }

    accessMode = flags & O_ACCMODE;

    if (accessMode == O_RDWR)
    {
        /* A read/write fd is the preferred path.  This is also the only path
         * available to embedders using a pty without a controlling terminal. */
        return context->writeFd;
    }

    /* stdout is commonly O_WRONLY even when it names the controlling tty.
     * Query through /dev/tty only when it resolves to the exact same tty; a
     * different controlling terminal must never receive a cursor query. */
    queryFd = open("/dev/tty", O_RDWR | O_NOCTTY);

    if (queryFd < 0 || isatty(queryFd) == 0)
    {
        if (queryFd >= 0)
        {
            (void)close(queryFd);
        }

        return -1;
    }

    nameLimit = fpathconf(queryFd, _PC_PATH_MAX);
    if (nameLimit <= 0 || (uintmax_t)nameLimit >= SIZE_MAX)
        goto unavailable;
    nameSize = (size_t)nameLimit + 1U;
    writeTty = malloc(nameSize);
    queryTty = malloc(nameSize);
    if (writeTty == NULL || queryTty == NULL ||
        ttyname_r(context->writeFd, writeTty, nameSize) != 0 ||
        ttyname_r(queryFd, queryTty, nameSize) != 0 || strcmp(writeTty, queryTty) != 0)
        goto unavailable;
    free(writeTty);
    free(queryTty);
    return queryFd;

unavailable:
    free(writeTty);
    free(queryTty);
    (void)close(queryFd);
    return -1;
}

bool Platform_QueryCursor(Context *context, uint32_t *rowOut, uint32_t *colOut)
{
    RespParser *parser;
    TermiosSaved saved;
    struct timespec start;
    struct timespec deadline;
    int originalFlags;
    int queryFd = -1;
    bool flagsChanged = false;
    bool closeQueryFd = false;
    bool found = false;

    if (context == NULL || rowOut == NULL || colOut == NULL || context->emitBuffer.count != 0u)
    {
        return false;
    }

    queryFd = Sixel_OpenQueryFd(context);

    if (queryFd < 0)
    {
        return false;
    }

    closeQueryFd = queryFd != context->writeFd;

    parser = context->sixelParser;

    if (parser == NULL)
    {
        parser = malloc(sizeof *parser);

        if (parser == NULL || !RespParser_Init(parser))
        {
            free(parser);

            if (closeQueryFd)
            {
                (void)close(queryFd);
            }

            return false;
        }

        context->sixelParser = parser;
    }
    else if (!RespParser_Init(parser))
    {
        if (closeQueryFd)
        {
            (void)close(queryFd);
        }
        return false;
    }

    if (!Termios_SaveRaw(queryFd, &saved))
    {
        if (closeQueryFd)
        {
            (void)close(queryFd);
        }
        return false;
    }

    originalFlags = fcntl(queryFd, F_GETFL);

    if (originalFlags < 0
        || ((originalFlags & O_NONBLOCK) == 0
            && fcntl(queryFd, F_SETFL, originalFlags | O_NONBLOCK) != 0))
    {
        Termios_Restore(queryFd, &saved);
        if (closeQueryFd)
        {
            (void)close(queryFd);
        }
        return false;
    }

    flagsChanged = (originalFlags & O_NONBLOCK) == 0;

    if (!Sixel_WriteQuery(queryFd) || !Terminal_Clock(&start))
    {
        goto done;
    }

    deadline = start;
    deadline.tv_nsec += 50000000L;

    if (deadline.tv_nsec >= 1000000000L)
    {
        deadline.tv_sec += 1;
        deadline.tv_nsec -= 1000000000L;
    }

    for (;;)
    {
        struct timespec now;
        struct pollfd pollFd;
        int timeout;

        if (!Terminal_Clock(&now))
        {
            break;
        }

        timeout = Sixel_RemainingMs(&now, &deadline);

        if (timeout == 0)
        {
            break;
        }

        pollFd.fd = queryFd;
        pollFd.events = POLLIN;
        pollFd.revents = 0;

        if (poll(&pollFd, 1u, timeout) < 0)
        {
            if (errno == EINTR)
            {
                continue;
            }
            break;
        }

        if ((pollFd.revents & (POLLIN | POLLHUP | POLLERR)) == 0)
        {
            continue;
        }

        for (;;)
        {
            uint8_t bytes[256];
            ssize_t count = read(queryFd, bytes, sizeof bytes);
            ssize_t index;

            if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
            {
                break;
            }

            if (count <= 0)
            {
                break;
            }

            for (index = 0; index < count; ++index)
            {
                RespEvent event;

                RespParser_Feed(parser, bytes[index]);

                while (RespParser_Poll(parser, &event))
                {
                    if (event.kind == RespEvent_CursorReport)
                    {
                        *rowOut = event.a;
                        *colOut = event.b;
                        found = true;
                    }
                    else if (event.kind == RespEvent_Passthrough
                             && !Buffer_AppendByte(&context->probePassthrough, event.byte))
                    {
                        found = false;
                    }
                }
            }

            if (found)
            {
                goto done;
            }
        }

        if (found)
        {
            break;
        }
    }

done:
    RespParser_Finish(parser);

    {
        RespEvent event;

        while (RespParser_Poll(parser, &event))
        {
            if (event.kind == RespEvent_CursorReport)
            {
                *rowOut = event.a;
                *colOut = event.b;
                found = true;
            }
            else if (event.kind == RespEvent_Passthrough)
            {
                (void)Buffer_AppendByte(&context->probePassthrough, event.byte);
            }
        }
    }

    if (flagsChanged)
    {
        (void)fcntl(queryFd, F_SETFL, originalFlags);
    }

    Termios_Restore(queryFd, &saved);
    if (closeQueryFd)
    {
        (void)close(queryFd);
    }
    return found;
}
#else
bool Platform_QueryCursor(Context *context, uint32_t *rowOut, uint32_t *colOut)
{
    (void)context;
    (void)rowOut;
    (void)colOut;
    return false;
}
#endif
#endif
