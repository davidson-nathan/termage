#include "platform/io.h"
#include "platform/terminal.h"
#include "platform/time.h"
#include "detect/detect.h"
#include "termage.h"
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); return 1; } } while (0)

typedef struct Capture { unsigned char bytes[65536]; size_t count; } Capture;
static int Capture_Write(void *user, const void *data, size_t size)
{
    Capture *capture = user;
    if (size > sizeof capture->bytes - capture->count) return 1;
    memcpy(capture->bytes + capture->count, data, size);
    capture->count += size;
    return 0;
}

static int Test_Detection(void)
{
    char *local[] = {"WT_SESSION=local", NULL};
    char *remote[] = {"WT_SESSION=local", "SSH_CONNECTION=remote", NULL};
    char *mux[] = {"WT_SESSION=local", "TMUX=present", NULL};
    char *screen[] = {"WT_SESSION=local", "TERM=screen-256color", NULL};
    EnvResult env;
    CHECK(Detect_EnvScan(local, &env) == TERMAGE_STATUS_OK && env.windowsTerminalHint);
    CHECK(Detect_EnvScan(remote, &env) == TERMAGE_STATUS_OK && !env.windowsTerminalHint);
    CHECK(Detect_EnvScan(mux, &env) == TERMAGE_STATUS_OK && !env.windowsTerminalHint);
    CHECK(Detect_EnvScan(screen, &env) == TERMAGE_STATUS_OK && !env.windowsTerminalHint);
    return 0;
}

static int Test_Output(void)
{
    const unsigned char pixels[] = {255, 0, 0, 255, 0, 255, 0, 255};
    const termage_protocol protocols[] = {TERMAGE_PROTOCOL_HALFBLOCK, TERMAGE_PROTOCOL_BLOCKFIT,
        TERMAGE_PROTOCOL_DOT_CELL, TERMAGE_PROTOCOL_SIXEL};
    size_t i, written = 42;
    uint64_t first, last;
    CHECK(Platform_MonotonicNs(&first) && Platform_MonotonicNs(&last) && last >= first);
    CHECK(Platform_Write(-1, pixels, sizeof pixels, &written) == TERMAGE_STATUS_IO && written == 0);
    for (i = 0; i < sizeof protocols / sizeof protocols[0]; ++i)
    {
        Capture capture = {{0}, 0};
        termage_context *ctx = NULL;
        termage_image *image = NULL;
        termage_config config = {0};
        config.write_fd = -1;
        config.write_fn = Capture_Write;
        config.write_user_data = &capture;
        config.protocol_override = protocols[i];
        CHECK(termage_context_create(&ctx, &config) == TERMAGE_STATUS_OK);
        CHECK(termage_detect(ctx, -1) == TERMAGE_STATUS_OK);
        CHECK(termage_image_create_rgba(ctx, pixels, 2, 1, 8, &image) == TERMAGE_STATUS_OK);
        CHECK(termage_draw(ctx, image, NULL) == TERMAGE_STATUS_OK);
        CHECK(termage_flush(ctx) == TERMAGE_STATUS_OK && capture.count > 0);
        termage_image_destroy(image);
        termage_context_destroy(ctx);
    }
    for (i = 0; i < 2; ++i)
    {
        termage_context *ctx = NULL;
        termage_config config = {0};
        config.write_fd = -1;
        config.protocol_override = i ? TERMAGE_PROTOCOL_ITERM2 : TERMAGE_PROTOCOL_KITTY_GRAPHICS;
        CHECK(termage_context_create(&ctx, &config) == TERMAGE_STATUS_UNSUPPORTED);
        termage_context_destroy(ctx);
    }
    return 0;
}

static int Test_Redirection(void)
{
    wchar_t dir[MAX_PATH], path[MAX_PATH];
    unsigned char input[] = {0, 10, 13, 0xff}, output[4] = {0};
    DWORD n;
    HANDLE handle;
    int fd;
    size_t written;
    CHECK(GetTempPathW(MAX_PATH, dir) && GetTempFileNameW(dir, L"tmg", 0, path));
    handle = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(handle != INVALID_HANDLE_VALUE);
    fd = _open_osfhandle((intptr_t)handle, _O_BINARY);
    CHECK(fd >= 0 && !Platform_IsTty(fd));
    CHECK(Platform_Write(fd, input, sizeof input, &written) == TERMAGE_STATUS_OK && written == sizeof input);
    CHECK(SetFilePointer(handle, 0, NULL, FILE_BEGIN) != INVALID_SET_FILE_POINTER);
    CHECK(ReadFile(handle, output, sizeof output, &n, NULL) && n == sizeof output);
    CHECK(memcmp(input, output, sizeof input) == 0);
    {
        termage_config config = {0};
        termage_context *ctx = NULL;
        termage_protocol protocol;
        config.write_fd = fd;
        CHECK(_putenv_s("WT_SESSION", "inherited") == 0);
        CHECK(_putenv_s("TERMAGE_PROTOCOL", "") == 0);
        CHECK(termage_context_create(&ctx, &config) == TERMAGE_STATUS_OK);
        CHECK(termage_detect(ctx, -1) == TERMAGE_STATUS_OK);
        CHECK(termage_context_get_protocol(ctx, &protocol) == TERMAGE_STATUS_OK);
        CHECK(protocol == TERMAGE_PROTOCOL_BLOCKFIT);
        termage_context_destroy(ctx);
    }
    CHECK(_close(fd) == 0);
    CHECK(DeleteFileW(path));
    return 0;
}

static int Test_HostProbe(void)
{
    Capture capture = {{0}, 0};
    termage_config config = {0};
    termage_context *ctx = NULL;
    termage_protocol protocol;
    termage_cell_metrics metrics;
    char passthrough[8] = {0};
    size_t size;
    static const char response[] = "x\x1b[?1;4c\x1b[6;16;8t";
    config.write_fd = -1;
    config.write_fn = Capture_Write;
    config.write_user_data = &capture;
    CHECK(termage_context_create(&ctx, &config) == TERMAGE_STATUS_OK);
    CHECK(termage_probe_begin(ctx) == TERMAGE_STATUS_OK && capture.count > 0);
    CHECK(termage_probe_feed(ctx, response, 4) == TERMAGE_STATUS_OK);
    CHECK(termage_probe_feed(ctx, response + 4, sizeof response - 1 - 4) == TERMAGE_STATUS_OK);
    CHECK(termage_probe_end(ctx, &protocol) == TERMAGE_STATUS_OK && protocol == TERMAGE_PROTOCOL_SIXEL);
    CHECK(termage_context_get_cell_metrics(ctx, &metrics) == TERMAGE_STATUS_OK);
    CHECK(metrics.cell_width_px == 8 && metrics.cell_height_px == 16);
    CHECK(termage_probe_read_passthrough(ctx, passthrough, sizeof passthrough, &size) == TERMAGE_STATUS_OK);
    CHECK(size == 1 && passthrough[0] == 'x');
    termage_context_destroy(ctx);
    return 0;
}

static int Test_Utf8File(void)
{
    wchar_t dir[MAX_PATH], original[MAX_PATH], path[MAX_PATH + 16];
    char utf8[(MAX_PATH + 16) * 4];
    unsigned char bytes[4096];
    FILE *fixture;
    HANDLE file;
    DWORD written;
    size_t count;
    termage_context *ctx = NULL;
    termage_image *image = NULL;
    CHECK(GetTempPathW(MAX_PATH, dir) && GetTempFileNameW(dir, L"tmg", 0, original));
    CHECK(wcslen(original) + 7 < sizeof path / sizeof path[0]);
    wcscpy(path, original);
    wcscat(path, L" \x00e9.png");
    CHECK(MoveFileW(original, path));
    fixture = fopen("tests/fixtures/jpeg/one_by_one.jpg", "rb");
    CHECK(fixture != NULL);
    count = fread(bytes, 1, sizeof bytes, fixture);
    CHECK(count > 0 && !ferror(fixture) && fclose(fixture) == 0);
    file = CreateFileW(path, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(file != INVALID_HANDLE_VALUE);
    CHECK(WriteFile(file, bytes, (DWORD)count, &written, NULL) && written == count);
    CHECK(CloseHandle(file));
    CHECK(WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, path, -1, utf8, sizeof utf8, NULL, NULL));
    CHECK(termage_context_create(&ctx, NULL) == TERMAGE_STATUS_OK);
    CHECK(termage_image_load_file(ctx, utf8, &image) == TERMAGE_STATUS_OK);
    termage_image_destroy(image);
    termage_context_destroy(ctx);
    CHECK(DeleteFileW(path));
    return 0;
}

int main(void)
{
    CHECK(Test_Detection() == 0);
    CHECK(Test_Output() == 0);
    CHECK(Test_Redirection() == 0);
    CHECK(Test_HostProbe() == 0);
    CHECK(Test_Utf8File() == 0);
    return 0;
}
