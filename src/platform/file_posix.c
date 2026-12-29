#if !defined(_POSIX_C_SOURCE) && !defined(_GNU_SOURCE) && !defined(_DEFAULT_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#if !defined(_XOPEN_SOURCE) && !defined(_GNU_SOURCE)
#define _XOPEN_SOURCE 700
#endif
#include "platform/platform.h"
#if TERMAGE_HAS_POSIX_COMPAT
#include "platform/file.h"

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static bool File_Grow(uint8_t **buffer, size_t *capacity, size_t needed)
{
    size_t newCapacity;
    uint8_t *newBuffer;

    if (needed <= *capacity)
    {
        return true;
    }

    newCapacity = *capacity == 0 ? 4096u : *capacity;

    while (newCapacity < needed)
    {
        if (newCapacity > SIZE_MAX / 2u)
        {
            newCapacity = needed;
            break;
        }

        newCapacity *= 2u;
    }

    newBuffer = realloc(*buffer, newCapacity);

    if (newBuffer == NULL)
    {
        return false;
    }

    *buffer = newBuffer;
    *capacity = newCapacity;

    return true;
}

static void File_Stamp(const struct stat *info, PlatformFileStamp *stamp)
{
    stamp->device = (uintmax_t)info->st_dev;
    stamp->inode = (uintmax_t)info->st_ino;
    stamp->size = info->st_size < 0 ? 0U : (uintmax_t)info->st_size;
    stamp->regular = S_ISREG(info->st_mode);
#if TERMAGE_OS_MACOS && defined(_POSIX_C_SOURCE) && !defined(_DARWIN_C_SOURCE)
    stamp->modifiedSeconds = info->st_mtime;
    stamp->modifiedNanoseconds = info->st_mtimensec;
    stamp->changedSeconds = info->st_ctime;
    stamp->changedNanoseconds = info->st_ctimensec;
#elif TERMAGE_OS_MACOS
    stamp->modifiedSeconds = info->st_mtimespec.tv_sec;
    stamp->modifiedNanoseconds = info->st_mtimespec.tv_nsec;
    stamp->changedSeconds = info->st_ctimespec.tv_sec;
    stamp->changedNanoseconds = info->st_ctimespec.tv_nsec;
#elif TERMAGE_OS_LINUX || (TERMAGE_OS_UNIX_GENERIC && TERMAGE_UNIX_STAT_TIM)
    stamp->modifiedSeconds = info->st_mtim.tv_sec;
    stamp->modifiedNanoseconds = info->st_mtim.tv_nsec;
    stamp->changedSeconds = info->st_ctim.tv_sec;
    stamp->changedNanoseconds = info->st_ctim.tv_nsec;
#else
    /* Without precise timestamps file transport cannot establish identity. */
    stamp->regular = false;
    stamp->modifiedSeconds = stamp->changedSeconds = 0;
    stamp->modifiedNanoseconds = stamp->changedNanoseconds = 0;
#endif
}

char *Platform_CanonicalPath(const char *path)
{
    return path == NULL ? NULL : realpath(path, NULL);
}

static bool File_StampMatches(const PlatformFileStamp *a, const PlatformFileStamp *b)
{
    return a->regular && b->regular && a->device == b->device && a->inode == b->inode &&
           a->size == b->size && a->modifiedSeconds == b->modifiedSeconds &&
           a->modifiedNanoseconds == b->modifiedNanoseconds &&
           a->changedSeconds == b->changedSeconds && a->changedNanoseconds == b->changedNanoseconds;
}

termage_status File_ReadWithMetadata(const char *path, uint8_t **outData,
                                     size_t *outSize, PlatformFileStamp *outFileStat)
{
    int descriptor;
    struct stat fileInfo;
    uint8_t *buffer;
    size_t capacity;
    size_t count;
    const size_t maxBytes = (size_t)TERMAGE_MAX_FILE_BYTES;
    termage_status status;

    if (path == NULL || outData == NULL || outSize == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    descriptor = open(path, O_RDONLY);

    if (descriptor < 0)
    {
        return TERMAGE_STATUS_IO;
    }

    if (fstat(descriptor, &fileInfo) < 0)
    {
        (void)close(descriptor);
        return TERMAGE_STATUS_IO;
    }

    if (fileInfo.st_size < 0 || (uintmax_t)fileInfo.st_size > (uintmax_t)maxBytes)
    {
        (void)close(descriptor);
        return TERMAGE_STATUS_IO;
    }

    buffer = NULL;
    capacity = 0;
    count = 0;
    status = TERMAGE_STATUS_OK;

    for (;;)
    {
        ssize_t readCount;

        if (count == capacity)
        {
            size_t needed;

            if (count == maxBytes)
            {
                uint8_t extraByte;

                do
                {
                    readCount = read(descriptor, &extraByte, 1u);
                } while (readCount < 0 && errno == EINTR);

                if (readCount < 0)
                {
                    status = TERMAGE_STATUS_IO;
                    break;
                }

                if (readCount > 0)
                {
                    status = TERMAGE_STATUS_IO;
                    break;
                }

                break;
            }

            needed = count + 1u;

            if (!File_Grow(&buffer, &capacity, needed))
            {
                status = TERMAGE_STATUS_OUT_OF_MEMORY;
                break;
            }
        }

        do
        {
            readCount = read(descriptor, buffer + count, capacity - count);
        } while (readCount < 0 && errno == EINTR);

        if (readCount < 0)
        {
            status = TERMAGE_STATUS_IO;
            break;
        }

        if (readCount == 0)
        {
            break;
        }

        count += (size_t)readCount;

        if (count > maxBytes)
        {
            status = TERMAGE_STATUS_IO;
            break;
        }
    }

    if (close(descriptor) < 0 && status == TERMAGE_STATUS_OK)
    {
        status = TERMAGE_STATUS_IO;
    }

    if (status != TERMAGE_STATUS_OK)
    {
        free(buffer);
        return status;
    }

    if (count == 0)
    {
        free(buffer);
        buffer = NULL;
    }

    *outData = buffer;
    *outSize = count;

    if (outFileStat != NULL)
    {
        File_Stamp(&fileInfo, outFileStat);
    }

    return TERMAGE_STATUS_OK;
}

bool Platform_ValidatePngPath(const char *path, const char *canonical,
                              const PlatformFileStamp *stamp, char *out, size_t capacity)
{
    static const uint8_t signature[8] = {0x89u, 0x50u, 0x4Eu, 0x47u, 0x0Du, 0x0Au, 0x1Au, 0x0Au};
    uint8_t bytes[sizeof signature];
    PlatformFileStamp actual;
    struct stat info;
    size_t offset = 0;
    int fd;
    bool valid = false;
    char *resolved;

    if (path == NULL || canonical == NULL || stamp == NULL || out == NULL || capacity == 0)
        return false;
    resolved = Platform_CanonicalPath(path);
    if (resolved == NULL)
        return false;
    if (strcmp(resolved, canonical) != 0 || strlen(resolved) >= capacity)
    {
        free(resolved);
        return false;
    }
    for (const unsigned char *p = (const unsigned char *)resolved; *p != 0; ++p)
    {
        if (*p < 0x20u || *p == 0x7Fu)
        {
            free(resolved);
            return false;
        }
    }
    fd = open(resolved, O_RDONLY);
    if (fd < 0)
    {
        free(resolved);
        return false;
    }
    if (fstat(fd, &info) == 0)
    {
        File_Stamp(&info, &actual);
        if (File_StampMatches(&actual, stamp) && actual.size >= sizeof signature &&
            actual.size <= TERMAGE_MAX_FILE_BYTES)
        {
            while (offset < sizeof bytes)
            {
                ssize_t n = read(fd, bytes + offset, sizeof bytes - offset);
                if (n < 0 && errno == EINTR)
                    continue;
                if (n <= 0)
                    break;
                offset += (size_t)n;
            }
            valid = offset == sizeof bytes && memcmp(bytes, signature, sizeof bytes) == 0;
        }
    }
    if (close(fd) != 0)
        valid = false;
    if (valid)
        memcpy(out, resolved, strlen(resolved) + 1);
    free(resolved);
    return valid;
}
#endif
