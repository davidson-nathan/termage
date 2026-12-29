/* Interactive Windows smoke test. Run with a GIF or WebP path and format. */
#include "termage.h"
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

int wmain(int argc, wchar_t **argv)
{
    FILE *file = NULL;
    unsigned char *data = NULL;
    long length;
    termage_context *ctx = NULL;
    termage_image *image = NULL;
    termage_animation *animation = NULL;
    termage_config config = {0};
    termage_placement placement = {0};
    termage_origin origin = {0};
    termage_status status = TERMAGE_STATUS_IO;
    uint64_t start, due = 0;
    int result = 1;
    if (argc != 3 || (wcscmp(argv[2], L"gif") && wcscmp(argv[2], L"webp")))
    {
        fputs("usage: windows_smoke <file> gif|webp\n", stderr);
        return 2;
    }
    file = _wfopen(argv[1], L"rb");
    if (!file || fseek(file, 0, SEEK_END) || (length = ftell(file)) <= 0 ||
        (unsigned long)length > 512u * 1024u * 1024u || fseek(file, 0, SEEK_SET)) goto done;
    data = malloc((size_t)length);
    if (!data || fread(data, 1, (size_t)length, file) != (size_t)length) goto done;
    config.write_fd = 1;
    status = termage_context_create(&ctx, &config);
    if (status != TERMAGE_STATUS_OK) goto done;
    status = termage_detect(ctx, -1);
    if (status != TERMAGE_STATUS_OK) goto done;
    status = termage_image_load(ctx, data, (size_t)length, &image);
    if (status != TERMAGE_STATUS_OK) goto done;
    placement.cols = 20;
    placement.rows = 8;
    placement.preserve_aspect = 1;
    origin.col = 2;
    origin.row = 2;
    origin.preserve_cursor = 1;
    status = termage_set_origin(ctx, &origin);
    if (status != TERMAGE_STATUS_OK) goto done;
    status = termage_draw(ctx, image, &placement);
    if (status != TERMAGE_STATUS_OK) goto done;
    status = termage_flush(ctx);
    if (status != TERMAGE_STATUS_OK) goto done;
    status = wcscmp(argv[2], L"gif") == 0
        ? termage_animation_load_gif(ctx, data, (size_t)length, &animation)
        : termage_animation_load_webp(ctx, data, (size_t)length, &animation);
    if (status != TERMAGE_STATUS_OK) goto done;
    start = GetTickCount64();
    status = termage_animation_play(animation, &placement, start, &due);
    if (status != TERMAGE_STATUS_OK) goto done;
    while (GetTickCount64() - start < 5000)
    {
        uint64_t now = GetTickCount64();
        if (due && now >= due)
        {
            status = termage_animation_tick(animation, now, &due);
            if (status != TERMAGE_STATUS_OK) goto done;
        }
        Sleep(10);
    }
    status = termage_animation_stop(animation);
    if (status != TERMAGE_STATUS_OK) goto done;
    status = termage_clear_region(ctx, 2, 2, 20, 8);
    if (status != TERMAGE_STATUS_OK) goto done;
    status = termage_flush(ctx);
    if (status != TERMAGE_STATUS_OK) goto done;
    status = termage_detect(ctx, -1);
    if (status != TERMAGE_STATUS_OK) goto done;
    {
        termage_cell_metrics metrics;
        if (termage_context_get_cell_metrics(ctx, &metrics) == TERMAGE_STATUS_OK)
            fprintf(stderr, "windows_smoke: current grid %u x %u\n", metrics.grid_cols, metrics.grid_rows);
    }
    result = 0;
done:
    if (result && status != TERMAGE_STATUS_OK)
        fprintf(stderr, "windows_smoke: %s\n", termage_status_string(status));
    termage_animation_destroy(animation);
    termage_image_destroy(image);
    termage_context_destroy(ctx);
    free(data);
    if (file) fclose(file);
    return result;
}
