#include "platform/platform.h"
#if TERMAGE_HAS_POSIX_COMPAT
#include "platform/io.h"
#include <errno.h>
#include <unistd.h>

termage_status Platform_Write(int fd, const uint8_t *data, size_t size, size_t *written)
{
    size_t offset = 0;
    while (offset < size)
    {
        ssize_t count = write(fd, data + offset, size - offset);
        if (count < 0 && errno == EINTR)
            continue;
        if (count <= 0)
        {
            *written = offset;
            return TERMAGE_STATUS_IO;
        }
        offset += (size_t)count;
    }
    *written = offset;
    return TERMAGE_STATUS_OK;
}
#endif
