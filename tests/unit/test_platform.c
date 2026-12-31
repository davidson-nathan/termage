#include "platform/io.h"
#include "platform/terminal.h"
#include "platform/time.h"

#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CHECK(condition) do { if (!(condition)) return 1; } while (0)
#define CHECK_CLEAN(condition) do { if (!(condition)) goto cleanup; } while (0)

int main(void)
{
    uint64_t first, second;
    int fds[2] = {-1, -1};
    int result = 1;
    size_t written = 0, readTotal = 0;
    const size_t size = 1024U * 1024U;
    uint8_t *data = malloc(size);
    uint8_t buffer[4096];
    PlatformWindow window;

    CHECK(data != NULL);
    memset(data, 0xA5, size);
    CHECK_CLEAN(Platform_MonotonicNs(&first) && Platform_MonotonicNs(&second) && second >= first);
    CHECK_CLEAN(!Platform_MonotonicNs(NULL));
    CHECK_CLEAN(pipe(fds) == 0);
    CHECK_CLEAN(!Platform_IsTty(fds[1]) && !Platform_Window(fds[1], &window));
    int flags = fcntl(fds[1], F_GETFL);
    CHECK_CLEAN(flags >= 0 && fcntl(fds[1], F_SETFL, flags | O_NONBLOCK) == 0);
    CHECK_CLEAN(Platform_Write(fds[1], data, size, &written) == TERMAGE_STATUS_IO);
    CHECK_CLEAN(written > 0 && written < size);
    while (readTotal < written)
    {
        ssize_t count = read(fds[0], buffer, sizeof buffer);
        CHECK_CLEAN(count > 0);
        CHECK_CLEAN(memcmp(buffer, data + readTotal, (size_t)count) == 0);
        readTotal += (size_t)count;
    }
    result = 0;
cleanup:
    if (fds[0] >= 0 && close(fds[0]) != 0) result = 1;
    if (fds[1] >= 0 && close(fds[1]) != 0) result = 1;
    free(data);
    return result;
}
