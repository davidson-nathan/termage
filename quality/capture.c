#include "termage.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int write_output(void *user, const void *data, size_t size)
{
    return fwrite(data, 1, size, (FILE *)user) == size ? 0 : -1;
}

int main(int argc, char **argv)
{
    static const char *names[] = {"halfblock", "sixel", "iterm2", "kitty", "blockfit", "dotcell"};
    static const int protocols[] = {TERMAGE_PROTOCOL_HALFBLOCK, TERMAGE_PROTOCOL_SIXEL,
        TERMAGE_PROTOCOL_ITERM2, TERMAGE_PROTOCOL_KITTY_GRAPHICS, TERMAGE_PROTOCOL_BLOCKFIT,
        TERMAGE_PROTOCOL_DOT_CELL};
    termage_config config = {0};
    termage_placement placement = {0};
    termage_context *context = NULL;
    termage_image *image = NULL;
    termage_status status;
    int found = 0;
    if (argc != 7) {
        fprintf(stderr, "usage: quality_capture renderer image cols rows depth output\n");
        return 2;
    }
    for (size_t i = 0; i < sizeof names / sizeof names[0]; ++i)
        if (strcmp(argv[1], names[i]) == 0) {
            config.protocol_override = protocols[i];
            found = 1;
        }
    if (!found) return 2;
    config.write_fd = -1;
    config.write_fn = write_output;
    config.color_depth_hint = atoi(argv[5]);
    config.cell_dither = TERMAGE_CELL_DITHER_OFF;
    placement.cols = (uint32_t)strtoul(argv[3], NULL, 10);
    placement.rows = (uint32_t)strtoul(argv[4], NULL, 10);
    placement.preserve_aspect = 0;
    if (!placement.cols || !placement.rows) return 2;
    FILE *output = fopen(argv[6], "wb");
    if (!output) return 1;
    config.write_user_data = output;
    status = termage_context_create(&context, &config);
    if (status == TERMAGE_STATUS_OK) status = termage_image_load_file(context, argv[2], &image);
    if (status == TERMAGE_STATUS_OK) status = termage_draw(context, image, &placement);
    if (status == TERMAGE_STATUS_OK) status = termage_flush(context);
    if (status != TERMAGE_STATUS_OK) fprintf(stderr, "%s\n", termage_status_string(status));
    termage_image_destroy(image);
    termage_context_destroy(context);
    if (fclose(output) != 0) return 1;
    return status == TERMAGE_STATUS_OK ? 0 : 1;
}
