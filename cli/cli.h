#ifndef TERMAGE_CLI_H
#define TERMAGE_CLI_H

#include "termage.h"
#include <stdint.h>
#include <stdio.h>

typedef enum CliCommand
{
    CLI_IMAGE, CLI_PLAY, CLI_STREAM, CLI_INFO, CLI_DETECT, CLI_DOCTOR, CLI_CONFIG_CHECK,
    CLI_CONFIG_SHOW, CLI_CLEAR, CLI_HELP, CLI_VERSION
} CliCommand;

typedef struct CliOptions
{
    CliCommand command;
    const char *path;
    char output[4096];
    const char *config_path;
    const char *format;
    termage_config config;
    termage_placement placement;
    termage_origin origin;
    int has_origin;
    int json;
    int no_probe;
    uint32_t loops;
    uint32_t width, height, fps;
    termage_pixel_format pixel_format;
    termage_animation_options animation;
    char cell_size[64], kitty_payload[64], kitty_zlib[64], kitty_verbose[64];
    char exif[64], windows_output[64];
} CliOptions;

/* Returns 0 on success, 2 for usage errors, 1 for configuration I/O errors. */
int cli_parse(int argc, char **argv, CliOptions *options);
void cli_help(void);
int cli_run(const CliOptions *options);
int cli_validate_environment(int verbose);
FILE *cli_open(const char *path, const char *mode);
const char *cli_protocol_name(termage_protocol protocol);
#endif
