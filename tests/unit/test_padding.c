#include "termage.h"

#include <stdio.h>
#include <string.h>

#define CHECK(expr)                                                                                \
    do                                                                                             \
    {                                                                                              \
        if (!(expr))                                                                               \
        {                                                                                          \
            fprintf(stderr, "%d: %s\n", __LINE__, #expr);                                          \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

typedef struct Capture
{
    char bytes[65536];
    size_t count;
} Capture;

static int CaptureWrite(void *userData, const void *data, size_t size)
{
    Capture *capture = userData;
    if (size > sizeof capture->bytes - capture->count)
        return 1;
    memcpy(capture->bytes + capture->count, data, size);
    capture->count += size;
    return 0;
}

static int CaptureContains(const Capture *capture, const char *sequence)
{
    size_t size = strlen(sequence);
    if (size > capture->count)
        return 0;
    for (size_t index = 0U; index + size <= capture->count; ++index)
        if (memcmp(capture->bytes + index, sequence, size) == 0)
            return 1;
    return 0;
}

int main(void)
{
    static const termage_protocol protocols[] = {
#ifndef _WIN32
        TERMAGE_PROTOCOL_KITTY_GRAPHICS, TERMAGE_PROTOCOL_ITERM2,
#endif
        TERMAGE_PROTOCOL_SIXEL,
        TERMAGE_PROTOCOL_BLOCKFIT,       TERMAGE_PROTOCOL_HALFBLOCK, TERMAGE_PROTOCOL_DOT_CELL};
    static const uint8_t pixel[4] = {255U, 0U, 0U, 255U};

    for (size_t index = 0U; index < sizeof protocols / sizeof protocols[0]; ++index)
    {
        Capture capture = {0};
        termage_config config = {.write_fd = -1,
                                 .write_fn = CaptureWrite,
                                 .write_user_data = &capture,
                                 .protocol_override = (int)protocols[index]};
        termage_context *context = NULL;
        termage_image *image = NULL;
        termage_origin origin = {.col = 4U, .row = 2U, .preserve_cursor = 1};
        termage_placement placement = {
            .cols = 5U,
            .rows = 4U,
            .halign = -1,
            .valign = -1,
            .padding = {.top = 1U, .right = 1U, .bottom = 1U, .left = 2U}};

        CHECK(termage_context_create(&context, &config) == TERMAGE_STATUS_OK);
        CHECK(termage_set_origin(context, &origin) == TERMAGE_STATUS_OK);
        CHECK(termage_image_create_rgba(context, pixel, 1U, 1U, 4U, &image) == TERMAGE_STATUS_OK);
        CHECK(termage_draw(context, image, &placement) == TERMAGE_STATUS_OK);
        CHECK(termage_flush(context) == TERMAGE_STATUS_OK);
        CHECK(CaptureContains(&capture, "\x1b[4;7H"));
        if (protocols[index] == TERMAGE_PROTOCOL_DOT_CELL)
            CHECK(CaptureContains(&capture, "\x1b[4;7H\x1b[4;7H"));
        CHECK(CaptureContains(&capture, "\x1b"
                                        "7"));
        CHECK(CaptureContains(&capture, "\x1b"
                                        "8"));

        termage_image_destroy(image);
        termage_context_destroy(context);
    }
    return 0;
}
