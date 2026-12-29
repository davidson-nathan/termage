#include "platform/io.h"
#include "platform/terminal.h"
#include "platform/time.h"

#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CHECK(condition) do { if (!(condition)) return 1; } while (0)

int main(void)
{
    uint64_t first, second;
    int fds[2];
    size_t written = 0, readTotal = 0;
    const size_t size = 1024U * 1024U;
    uint8_t *data = malloc(size);
    uint8_t buffer[4096];
    PlatformWindow window;

    CHECK(data != NULL);
    memset(data, 0xA5, size);
    CHECK(Platform_MonotonicNs(&first) && Platform_MonotonicNs(&second) && second >= first);
    CHECK(!Platform_MonotonicNs(NULL));
    CHECK(pipe(fds) == 0);
    CHECK(!Platform_IsTty(fds[1]) && !Platform_Window(fds[1], &window));
    int flags = fcntl(fds[1], F_GETFL);
    CHECK(flags >= 0 && fcntl(fds[1], F_SETFL, flags | O_NONBLOCK) == 0);
    CHECK(Platform_Write(fds[1], data, size, &written) == TERMAGE_STATUS_IO);
    CHECK(written > 0 && written < size);
    while (readTotal < written)
    {
        ssize_t count = read(fds[0], buffer, sizeof buffer);
        CHECK(count > 0);
        CHECK(memcmp(buffer, data + readTotal, (size_t)count) == 0);
        readTotal += (size_t)count;
    }
    CHECK(close(fds[0]) == 0 && close(fds[1]) == 0);
    free(data);
    return 0;
}
