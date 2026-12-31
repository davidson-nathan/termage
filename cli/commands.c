#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#include "cli.h"
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#include <io.h>
#define cli_isatty _isatty
#else
#include <unistd.h>
#include <time.h>
#define cli_isatty isatty
#endif

#define CLI_FILE_LIMIT ((size_t)512U * 1024U * 1024U)

const char *cli_protocol_name(termage_protocol p)
{
    switch (p)
    {
    case TERMAGE_PROTOCOL_KITTY_GRAPHICS: return "kitty";
    case TERMAGE_PROTOCOL_ITERM2: return "iterm2";
    case TERMAGE_PROTOCOL_SIXEL: return "sixel";
    case TERMAGE_PROTOCOL_HALFBLOCK: return "halfblock";
    case TERMAGE_PROTOCOL_BLOCKFIT: return "blockfit";
    case TERMAGE_PROTOCOL_DOT_CELL: return "dotcell";
    default: return "none";
    }
}

static int equal_ci(const char *a, const char *b)
{
    while (*a && *b)
    {
        if (tolower((unsigned char)*a++) != tolower((unsigned char)*b++)) return 0;
    }
    return *a == *b;
}

static int one_of(const char *s, const char *const *values, size_t n)
{
    size_t i;
    for (i = 0; i < n; ++i) if (equal_ci(s, values[i])) return 1;
    return 0;
}

static int valid_cell(const char *s)
{
    uint64_t n = 0;
    int digits = 0, axis = 0;
    for (; *s; ++s)
    {
        if ((*s == 'x' || *s == 'X') && !axis && digits && n)
        { axis = 1; n = 0; digits = 0; continue; }
        if (*s < '0' || *s > '9') return 0;
        n = n * 10U + (unsigned)(*s - '0');
        if (n > UINT32_MAX) return 0;
        digits = 1;
    }
    return axis && digits && n;
}

int cli_validate_environment(int verbose)
{
    static const char *const protocols[] = {"auto","kitty","iterm2","sixel","halfblock","blockfit","dotcell"};
    static const char *const resolutions[] = {"low","medium","high","extra"};
    static const char *const dithers[] = {"off","fs"};
    static const char *const depths[] = {"16","256","24"};
    static const char *const grids[] = {"2","4","8"};
    static const char *const glyphs[] = {"minimal","standard","full"};
    struct EnvRule { const char *name; const char *const *values; size_t count; };
    static const struct EnvRule rules[] = {
        {"TERMAGE_PROTOCOL",protocols,7}, {"TERMAGE_RES",resolutions,4},
        {"TERMAGE_DITHER",dithers,2}, {"TERMAGE_DEPTH",depths,3},
        {"TERMAGE_BLOCKFIT_GRID",grids,3}, {"TERMAGE_BLOCKFIT_GLYPHS",glyphs,3},
        {"TERMAGE_CELL",NULL,0}
    };
    size_t i;
    int valid = 1;
    for (i = 0; i < sizeof rules / sizeof rules[0]; ++i)
    {
        const char *v = getenv(rules[i].name);
        if (v && !(rules[i].values ? one_of(v, rules[i].values, rules[i].count) : valid_cell(v)))
        {
            valid = 0;
            if (verbose) fprintf(stderr, "termage: invalid %s value '%s'\n", rules[i].name, v);
        }
    }
    {
        static const char *const payload[] = {"auto","raw","png"};
        static const char *const switches[] = {"on","off"};
        static const char *const windows[] = {"auto","native","vt"};
        static const char *const levels[] = {"1","2","3","4","5","6","7","8","9"};
        static const char *const verbose_values[] = {"0","1"};
        static const struct EnvRule extra[] = {
            {"TERMAGE_KITTY_GRAPHICS_PAYLOAD",payload,3}, {"TERMAGE_EXIF",switches,2},
            {"TERMAGE_WINDOWS_OUTPUT",windows,3}, {"TERMAGE_KITTY_ANIM_ZLIB_LEVEL",levels,9},
            {"TERMAGE_KITTY_GRAPHICS_VERBOSE",verbose_values,2}
        };
        for (i = 0; i < sizeof extra / sizeof extra[0]; ++i)
        {
            const char *v = getenv(extra[i].name);
            if (v && !one_of(v, extra[i].values, extra[i].count))
            {
                valid = 0;
                if (verbose) fprintf(stderr, "termage: invalid %s value '%s'\n", extra[i].name, v);
            }
        }
    }
    return valid;
}

static int apply_environment(const CliOptions *o)
{
    struct Override { const char *name, *value; };
    const struct Override values[] = {
        {"TERMAGE_CELL",o->cell_size}, {"TERMAGE_KITTY_GRAPHICS_PAYLOAD",o->kitty_payload},
        {"TERMAGE_KITTY_ANIM_ZLIB_LEVEL",o->kitty_zlib},
        {"TERMAGE_KITTY_GRAPHICS_VERBOSE",o->kitty_verbose}, {"TERMAGE_EXIF",o->exif},
        {"TERMAGE_WINDOWS_OUTPUT",o->windows_output}
    };
    size_t i;
    for (i = 0; i < sizeof values / sizeof values[0]; ++i)
    {
        if (!*values[i].value) continue;
#ifdef _WIN32
        if (_putenv_s(values[i].name, values[i].value) != 0)
#else
        if (setenv(values[i].name, values[i].value, 1) != 0)
#endif
        { fprintf(stderr, "termage: cannot set %s\n", values[i].name); return 1; }
    }
    return 0;
}

void cli_help(void)
{
    puts("Termage - terminal image viewer and diagnostics\n"
         "Usage: termage COMMAND [FILE] [OPTIONS]\n\n"
         "Commands\n"
         "  image FILE       Display a still image (FILE '-' reads stdin)\n"
         "  play FILE        Play a GIF or animated WebP\n"
         "  stream FILE      Play packed raw frames (FILE '-' reads stdin)\n"
         "  info FILE        Show decoded image dimensions and format\n"
         "  detect           Report the resolved terminal renderer and cell metrics\n"
         "  doctor           Check configuration and terminal detection\n"
         "  config check     Validate options and TERMAGE_* environment settings\n"
         "  config show      Show requested settings\n"
         "  clear            Clear the terminal using the selected renderer\n"
         "  help, version    Show help or version\n\n"
         "Options (also accepted as key=value in a --config FILE)\n"
         "  --renderer auto|kitty|iterm2|sixel|halfblock|dotcell|blockfit\n"
         "  --cols N --rows N                 Size in terminal cells\n"
         "  --stretch                         Disable aspect preservation\n"
         "  --halign left|center|right --valign top|center|bottom\n"
         "  --padding TOP,RIGHT,BOTTOM,LEFT   Cell padding; requires size\n"
         "  --offset XxY                      Pixel offsets for Kitty\n"
         "  --origin COL,ROW                  Zero-based terminal origin\n"
         "  --preserve-cursor --sync-output   Origin output controls\n"
         "  --layer above-text|behind-text|behind-background --order N\n"
         "  --probe-timeout MS                0 uses library default (max 10000)\n"
         "  --no-probe                        Disable interactive probing\n"
         "  --depth 0|16|256|24 --background RRGGBBAA\n"
         "  --cell-resolution auto|low|medium|high|extra\n"
         "  --cell-dither auto|off|fs --sixel-dither --dither\n"
         "  --blockfit-grid 0|2|4|8 --blockfit-glyphs auto|minimal|standard|full\n"
         "  --cell-size WxH --exif on|off --windows-output auto|native|vt\n"
         "  --kitty-payload auto|raw|png --kitty-zlib-level 1..9\n"
         "  --kitty-verbose on|off\n"
         "  --format auto|png|jpeg|webp|gif|qoi|svg  Pin image format\n"
         "  --loops N                         Playback loops, 0 repeats forever\n"
         "  --width N --height N --fps N      Raw stream dimensions and rate\n"
         "  --pixel-format rgb24|rgba32|bgra32\n"
         "  --queue-depth N --prepared-depth 0|1|2 --working-set-mib N\n"
         "  --drop-policy oldest|late|backpressure --max-lateness-ms N\n"
         "  --output FILE                     Render to file instead of stdout\n"
         "  --json                            Machine-readable diagnostic output\n"
         "  --config FILE                      Read settings from a file\n"
         "  --help, --version                  Show help or version\n\n"
         "Boolean flags accept =true or =false. CLI options override config file\n"
         "settings. TERMAGE_PROTOCOL overrides renderer selection. Use -- before\n"
         "a filename beginning with '-'. Enable --sync-output only when the\n"
         "terminal supports synchronized output.");
}

static int read_input(const char *path, uint8_t **out, size_t *size)
{
    FILE *file = strcmp(path, "-") == 0 ? stdin : cli_open(path, "rb");
    uint8_t *data = NULL;
    size_t used = 0, capacity = 0;
    if (!file) { fprintf(stderr, "termage: %s: %s\n", path, strerror(errno)); return 1; }
    for (;;)
    {
        size_t n;
        if (used == capacity)
        {
            size_t next = capacity ? capacity * 2U : 65536U;
            uint8_t *grown;
            if (next > CLI_FILE_LIMIT) next = CLI_FILE_LIMIT;
            if (next == capacity)
            {
                if (fgetc(file) == EOF && !ferror(file)) break;
                fprintf(stderr, "termage: input exceeds 512 MiB limit\n"); goto fail;
            }
            grown = realloc(data, next);
            if (!grown) { fprintf(stderr, "termage: out of memory\n"); goto fail; }
            data = grown; capacity = next;
        }
        n = fread(data + used, 1, capacity - used, file);
        used += n;
        if (!n)
        {
            if (ferror(file)) { fprintf(stderr, "termage: error reading %s\n", path); goto fail; }
            break;
        }
    }
    if (file != stdin) fclose(file);
    *out = data; *size = used;
    return 0;
fail:
    if (file != stdin) fclose(file);
    free(data);
    return 1;
}

static const char *input_format(const uint8_t *p, size_t n)
{
    if (n >= 8 && !memcmp(p, "\x89PNG\r\n\x1a\n", 8)) return "png";
    if (n >= 3 && p[0] == 0xff && p[1] == 0xd8 && p[2] == 0xff) return "jpeg";
    if (n >= 6 && (!memcmp(p, "GIF87a", 6) || !memcmp(p, "GIF89a", 6))) return "gif";
    if (n >= 12 && !memcmp(p, "RIFF", 4) && !memcmp(p + 8, "WEBP", 4)) return "webp";
    if (n >= 4 && !memcmp(p, "qoif", 4)) return "qoi";
    if (n >= 4)
    {
        size_t i, limit = n < 4096U ? n : 4096U;
        for (i = 0; i + 4U <= limit; ++i)
            if (!memcmp(p + i, "<svg", 4)) return "svg";
    }
    return "unknown";
}

static termage_status load_image(termage_context *ctx, const char *format, const uint8_t *data,
                                 size_t size, termage_image **image)
{
    if (!strcmp(format, "auto")) return termage_image_load(ctx, data, size, image);
    if (!strcmp(format, "png")) return termage_image_load_png(ctx, data, size, image);
    if (!strcmp(format, "jpeg")) return termage_image_load_jpeg(ctx, data, size, image);
    if (!strcmp(format, "webp")) return termage_image_load_webp(ctx, data, size, image);
    if (!strcmp(format, "gif")) return termage_image_load_gif(ctx, data, size, image);
    if (strcmp(input_format(data, size), format)) return TERMAGE_STATUS_DECODE;
    return termage_image_load(ctx, data, size, image);
}

static int output_write(void *user, const void *data, size_t size)
{
    FILE *file = user;
    return fwrite(data, 1, size, file) == size && fflush(file) == 0 ? 0 : -1;
}

static uint64_t now_ms(void)
{
#ifdef _WIN32
    return (uint64_t)GetTickCount64();
#else
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return 0;
    return (uint64_t)ts.tv_sec * 1000U + (uint64_t)ts.tv_nsec / 1000000U;
#endif
}

static volatile sig_atomic_t interrupted;
static void on_interrupt(int signum) { (void)signum; interrupted = 1; }

static void sleep_ms(uint64_t ms)
{
    if (ms > 50U) ms = 50U;
#ifdef _WIN32
    Sleep((DWORD)ms);
#else
    {
        struct timespec ts;
        ts.tv_sec = 0; ts.tv_nsec = (long)(ms * 1000000U);
        (void)nanosleep(&ts, NULL);
    }
#endif
}

static int report_status(const char *operation, termage_status status)
{
    fprintf(stderr, "termage: %s: %s\n", operation, termage_status_string(status));
    return 1;
}

static int play_animation(termage_context *ctx, const CliOptions *o, const uint8_t *data, size_t size)
{
    termage_animation *anim = NULL;
    termage_status status;
    uint64_t due = 0, cycle = 0, start;
    uint32_t count = 0, i;
    int result = 0;
    const char *format = input_format(data, size);
    if (strcmp(o->format, "auto") && strcmp(o->format, format))
    { fprintf(stderr, "termage: animation does not match requested format\n"); return 1; }
    if (!strcmp(format, "gif")) status = termage_animation_load_gif(ctx, data, size, &anim);
    else if (!strcmp(format, "webp")) status = termage_animation_load_webp(ctx, data, size, &anim);
    else { fprintf(stderr, "termage: play requires GIF or WebP\n"); return 1; }
    if (status != TERMAGE_STATUS_OK) return report_status("load animation", status);
    status = termage_animation_set_loop(anim, o->loops);
    if (status != TERMAGE_STATUS_OK) { result = report_status("set loops", status); goto done; }
    status = termage_animation_get_frame_count(anim, &count);
    if (status != TERMAGE_STATUS_OK) { result = report_status("frame count", status); goto done; }
    for (i = 0; i < count; ++i)
    {
        uint32_t delay = 0;
        status = termage_animation_get_frame_delay(anim, i, &delay);
        if (status != TERMAGE_STATUS_OK) { result = report_status("frame delay", status); goto done; }
        cycle += delay ? delay : 100U;
    }
    signal(SIGINT, on_interrupt);
    start = now_ms();
    status = termage_animation_play(anim, &o->placement, start, &due);
    if (status != TERMAGE_STATUS_OK) { result = report_status("play", status); goto done; }
    status = termage_flush(ctx);
    if (status != TERMAGE_STATUS_OK) { result = report_status("flush", status); goto stop; }
    /* A zero deadline immediately after play means Kitty owns the clock. */
    if (!due)
    {
        uint64_t duration = o->loops && cycle > UINT64_MAX / o->loops ? UINT64_MAX : cycle * o->loops;
        while (!interrupted && (!o->loops || now_ms() - start < duration)) sleep_ms(25);
    }
    else while (!interrupted && due)
    {
        uint64_t now = now_ms();
        if (now < due) { sleep_ms(due - now); continue; }
        status = termage_animation_tick(anim, now, &due);
        if (status != TERMAGE_STATUS_OK) { result = report_status("tick", status); break; }
        status = termage_flush(ctx);
        if (status != TERMAGE_STATUS_OK) { result = report_status("flush", status); break; }
    }
stop:
    status = termage_animation_stop(anim);
    if (!result && status != TERMAGE_STATUS_OK) result = report_status("stop", status);
done:
    termage_animation_destroy(anim);
    return interrupted && !result ? 130 : result;
}

typedef struct RawSource
{
    FILE *file;
    size_t frame_bytes, stride;
    uint32_t width, height;
    termage_pixel_format format;
    uint64_t pts, duration;
} RawSource;

static void release_frame(void *data) { free(data); }

static int raw_next(void *user, termage_frame_ref *out)
{
    RawSource *source = user;
    termage_frame_view view = TERMAGE_FRAME_VIEW_INIT;
    uint8_t *pixels = malloc(source->frame_bytes);
    size_t size;
    if (!pixels) return -1;
    size = fread(pixels, 1, source->frame_bytes, source->file);
    if (size != source->frame_bytes)
    {
        int end = size == 0 && feof(source->file) && !ferror(source->file);
        free(pixels);
        return end ? 0 : -1;
    }
    if (UINT64_MAX - source->pts < source->duration) { free(pixels); return -1; }
    view.planes[0] = pixels;
    view.strides[0] = (ptrdiff_t)source->stride;
    view.width = source->width; view.height = source->height;
    view.plane_count = 1; view.format = source->format;
    view.pts_ns = source->pts; view.duration_ns = source->duration;
    source->pts += source->duration;
    out->view = view; out->release = release_frame; out->release_userdata = pixels;
    return 1;
}

static int stream_raw(termage_context *ctx, const CliOptions *o)
{
    RawSource source = {0};
    termage_frame_source_ops ops = {0};
    termage_animation *anim = NULL;
    termage_status status;
    uint64_t due = 0;
    int result = 0;
    /* cli_parse requires a path for CLI_STREAM. */
    source.file = !strcmp(o->path, "-") ? stdin : cli_open(o->path, "rb");
    if (!source.file) { fprintf(stderr, "termage: %s: %s\n", o->path, strerror(errno)); return 1; }
    source.width = o->width; source.height = o->height; source.format = o->pixel_format;
    source.stride = (size_t)o->width * (o->pixel_format == TERMAGE_PIXFMT_RGB24 ? 3U : 4U);
    source.frame_bytes = source.stride * o->height;
    source.duration = 1000000000ULL / o->fps;
    ops.struct_size = (uint32_t)sizeof ops;
    ops.version = TERMAGE_FRAME_SOURCE_OPS_VERSION;
    ops.next_frame = raw_next;
    status = termage_animation_create(ctx, &anim);
    if (status == TERMAGE_STATUS_OK) status = termage_animation_set_options(anim, &o->animation);
    if (status == TERMAGE_STATUS_OK) status = termage_animation_set_source(anim, &ops, &source);
    signal(SIGINT, on_interrupt);
    if (status == TERMAGE_STATUS_OK)
        status = termage_animation_play(anim, &o->placement, now_ms(), &due);
    if (status != TERMAGE_STATUS_OK) { result = report_status("start stream", status); goto done; }
    status = termage_flush(ctx);
    while (status == TERMAGE_STATUS_OK && !interrupted && due)
    {
        uint64_t now = now_ms();
        if (now < due) { sleep_ms(due - now); continue; }
        status = termage_animation_tick(anim, now, &due);
        if (status == TERMAGE_STATUS_WOULD_BLOCK) { status = TERMAGE_STATUS_OK; continue; }
        if (status == TERMAGE_STATUS_OK) status = termage_flush(ctx);
    }
    if (status != TERMAGE_STATUS_OK) result = report_status("stream", status);
    status = termage_animation_stop(anim);
    if (!result && status != TERMAGE_STATUS_OK) result = report_status("stop stream", status);
done:
    termage_animation_destroy(anim);
    if (source.file != stdin) fclose(source.file);
    return interrupted && !result ? 130 : result;
}

static void print_settings(const CliOptions *o)
{
    const termage_config *c = &o->config;
    const termage_placement *p = &o->placement;
    const char *protocol = c->protocol_override ? cli_protocol_name((termage_protocol)c->protocol_override) : "auto";
    static const char *const resolutions[] = {"auto","low","medium","high","extra"};
    static const char *const dithers[] = {"auto","off","fs"};
    static const char *const glyphs[] = {"auto","minimal","standard","full"};
    unsigned r = (unsigned)c->cell_resolution, d = (unsigned)c->cell_dither, g = (unsigned)c->blockfit_glyphs;
    uint32_t bg = c->background_rgba;
    uint32_t rgba = (bg << 8U) | (bg >> 24U);
    const char *res = r < 5 ? resolutions[r] : "unknown";
    const char *dither = d < 3 ? dithers[d] : "unknown";
    const char *glyph = g < 4 ? glyphs[g] : "unknown";
    static const char *const layers[] = {"above-text","behind-text","behind-background"};
    unsigned l = (unsigned)p->layer.plane;
    const char *layer = l < 3 ? layers[l] : "unknown";
    if (o->json)
    {
        printf("{\"renderer\":\"%s\",\"probe_timeout_ms\":%d,\"no_probe\":%s,"
               "\"depth\":%d,\"background_rgba\":\"%08x\",\"sixel_dither\":%s,"
               "\"cell_resolution\":\"%s\",\"cell_dither\":\"%s\","
               "\"blockfit_grid\":%u,\"blockfit_glyphs\":\"%s\","
               "\"cols\":%u,\"rows\":%u,\"preserve_aspect\":%s,"
               "\"halign\":%d,\"valign\":%d,\"layer\":\"%s\",\"order\":%u,"
               "\"padding\":[%u,%u,%u,%u],\"offset\":[%u,%u],"
               "\"has_origin\":%s,\"origin\":[%u,%u],\"preserve_cursor\":%s,"
               "\"sync_output\":%s,\"format\":\"%s\",\"loops\":%u",
               protocol,c->probe_timeout_ms,o->no_probe?"true":"false",
               c->color_depth_hint,(unsigned)rgba,c->sixel_dither?"true":"false",
               res,dither,(unsigned)c->blockfit_grid,glyph,(unsigned)p->cols,(unsigned)p->rows,
               p->preserve_aspect?"true":"false",(int)p->halign,(int)p->valign,layer,
               (unsigned)p->layer.order,(unsigned)p->padding.top,(unsigned)p->padding.right,
               (unsigned)p->padding.bottom,(unsigned)p->padding.left,(unsigned)p->offset_x_px,
               (unsigned)p->offset_y_px,o->has_origin?"true":"false",(unsigned)o->origin.col,
               (unsigned)o->origin.row,o->origin.preserve_cursor?"true":"false",
               o->origin.synchronized_output?"true":"false",o->format,(unsigned)o->loops);
        printf(",\"width\":%u,\"height\":%u,\"fps\":%u,\"pixel_format\":%d,"
               "\"queue_depth\":%u,\"prepared_depth\":%u,\"working_set_bytes\":%u,"
               "\"drop_policy\":%d,\"max_lateness_ns\":%llu,"
               "\"cell_size\":\"%s\",\"kitty_payload\":\"%s\",\"kitty_zlib_level\":\"%s\","
               "\"kitty_verbose\":\"%s\",\"exif\":\"%s\",\"windows_output\":\"%s\"}\n",
               (unsigned)o->width,(unsigned)o->height,(unsigned)o->fps,(int)o->pixel_format,
               (unsigned)o->animation.queue_depth,(unsigned)o->animation.prepared_queue_depth,
               (unsigned)o->animation.working_set_bytes,(int)o->animation.drop_policy,
               (unsigned long long)o->animation.max_lateness_ns,o->cell_size,o->kitty_payload,
               o->kitty_zlib,o->kitty_verbose,o->exif,o->windows_output);
    }
    else
    {
        printf("Requested renderer: %s\nProbe timeout: %d ms (0 = default)\nProbing disabled: %s\n"
               "Color depth: %d (0 = auto)\nBackground: %08x (RRGGBBAA; 00000000 = default)\n"
               "SIXEL dither: %s\nCell resolution: %s\nCell dither: %s\n"
               "BlockFit grid: %u\nBlockFit glyphs: %s\nSize: %u x %u cells\n"
               "Preserve aspect: %s\nAlignment: %d, %d\nLayer: %s (%u)\n"
               "Padding: %u,%u,%u,%u\nOffset: %ux%u\nOrigin: %u,%u%s\n"
               "Preserve cursor: %s\nSynchronized output: %s\nFormat: %s\nLoops: %u\n",
               protocol,c->probe_timeout_ms,o->no_probe?"yes":"no",c->color_depth_hint,(unsigned)rgba,
               c->sixel_dither?"on":"off",res,dither,(unsigned)c->blockfit_grid,glyph,
               (unsigned)p->cols,(unsigned)p->rows,p->preserve_aspect?"yes":"no",
               (int)p->halign,(int)p->valign,layer,(unsigned)p->layer.order,
               (unsigned)p->padding.top,(unsigned)p->padding.right,(unsigned)p->padding.bottom,
               (unsigned)p->padding.left,(unsigned)p->offset_x_px,(unsigned)p->offset_y_px,
               (unsigned)o->origin.col,(unsigned)o->origin.row,o->has_origin?"":" (unset)",
               o->origin.preserve_cursor?"yes":"no",o->origin.synchronized_output?"yes":"no",
               o->format,(unsigned)o->loops);
        printf("Stream: %u x %u, %u fps, pixel format %d\n"
               "Queue depth: %u, prepared depth: %u, working set: %u bytes\n"
               "Drop policy: %d, max lateness: %llu ns\n"
               "Cell size override: %s\nKitty payload: %s, zlib level: %s, verbose: %s\n"
               "EXIF: %s, Windows output: %s\n",
               (unsigned)o->width,(unsigned)o->height,(unsigned)o->fps,(int)o->pixel_format,
               (unsigned)o->animation.queue_depth,(unsigned)o->animation.prepared_queue_depth,
               (unsigned)o->animation.working_set_bytes,(int)o->animation.drop_policy,
               (unsigned long long)o->animation.max_lateness_ns,o->cell_size,o->kitty_payload,
               o->kitty_zlib,o->kitty_verbose,o->exif,o->windows_output);
    }
}

static int diagnostics(const CliOptions *o)
{
    termage_context *ctx = NULL;
    termage_config config = o->config;
    termage_cell_metrics metrics = {0};
    termage_protocol protocol = TERMAGE_PROTOCOL_NONE;
    uint32_t caps = 0;
    termage_status status;
    int valid = cli_validate_environment(o->command == CLI_CONFIG_CHECK || !o->json);
    int tty = cli_isatty(1) != 0;
    int probe = !o->no_probe && cli_isatty(2) ? 2 : -1;
    if (o->command == CLI_CONFIG_SHOW)
    { print_settings(o); return 0; }
    if (!valid && o->command == CLI_CONFIG_CHECK)
    {
        if (o->json) puts("{\"valid\":false}");
        return 1;
    }
    config.write_fd = probe;
    status = termage_context_create(&ctx, &config);
    if (status != TERMAGE_STATUS_OK) return report_status("create context", status);
    if (o->command == CLI_CONFIG_CHECK)
    {
        if (o->json) puts("{\"valid\":true}");
        else puts("Configuration is valid.");
        termage_context_destroy(ctx);
        return 0;
    }
    status = termage_detect(ctx, probe);
    (void)termage_context_get_protocol(ctx, &protocol);
    (void)termage_context_get_cell_metrics(ctx, &metrics);
    (void)termage_context_get_layer_caps(ctx, &caps);
    if (o->json)
        printf("{\"valid\":%s,\"stdout_tty\":%s,\"probed\":%s,\"renderer\":\"%s\","
               "\"cell_width_px\":%u,\"cell_height_px\":%u,\"cols\":%u,\"rows\":%u,"
               "\"layer_caps\":%u,\"detection_status\":%d}\n",
               valid?"true":"false",tty?"true":"false",probe>=0?"true":"false",
               cli_protocol_name(protocol),(unsigned)metrics.cell_width_px,(unsigned)metrics.cell_height_px,
               (unsigned)metrics.grid_cols,(unsigned)metrics.grid_rows,(unsigned)caps,(int)status);
    else
        printf("Configuration: %s\nStdout: %s\nProbing: %s\nRenderer: %s\n"
               "Cell: %u x %u px\nTerminal grid: %u x %u\nLayer capabilities: 0x%x\nDetection: %s\n",
               valid?"valid":"invalid",tty?"terminal":"redirected",probe>=0?"enabled":"disabled",
               cli_protocol_name(protocol),(unsigned)metrics.cell_width_px,(unsigned)metrics.cell_height_px,
               (unsigned)metrics.grid_cols,(unsigned)metrics.grid_rows,(unsigned)caps,
               termage_status_string(status));
    termage_context_destroy(ctx);
    return valid && status == TERMAGE_STATUS_OK ? 0 : 1;
}

int cli_run(const CliOptions *o)
{
    termage_context *ctx = NULL;
    termage_image *image = NULL;
    termage_config config = o->config;
    termage_protocol protocol = TERMAGE_PROTOCOL_NONE;
    termage_status status;
    uint8_t *data = NULL;
    size_t size = 0;
    FILE *output = NULL;
    int result = 0, keep_kitty = 0;
    int terminal = cli_isatty(1) && !strcmp(o->output, "-");
    int probe = !o->no_probe && terminal ? 1 : -1;
    const char *env_protocol;
    if (apply_environment(o)) return 1;
    if (o->command == CLI_HELP) { cli_help(); return 0; }
    if (o->command == CLI_VERSION) { printf("termage %s\n", termage_version()); return 0; }
    if (o->command == CLI_CONFIG_CHECK || o->command == CLI_CONFIG_SHOW ||
        o->command == CLI_DOCTOR || o->command == CLI_DETECT) return diagnostics(o);
#ifndef _WIN32
    signal(SIGPIPE, SIG_IGN);
#endif
    if (o->path && o->command != CLI_STREAM && read_input(o->path, &data, &size)) return 1;
    if (o->command == CLI_INFO)
    {
        uint32_t width = 0, height = 0;
        config.write_fd = -1;
        status = termage_context_create(&ctx, &config);
        if (status == TERMAGE_STATUS_OK) status = load_image(ctx, o->format, data, size, &image);
        if (status == TERMAGE_STATUS_OK) status = termage_image_get_size(image, &width, &height);
        if (status != TERMAGE_STATUS_OK) result = report_status("inspect image", status);
        else if (o->json)
            printf("{\"format\":\"%s\",\"width\":%u,\"height\":%u,\"bytes\":%zu}\n",
                   input_format(data,size),(unsigned)width,(unsigned)height,size);
        else
            printf("Format: %s\nWidth: %u\nHeight: %u\nEncoded bytes: %zu\n",
                   input_format(data,size),(unsigned)width,(unsigned)height,size);
        goto done;
    }
    if (strcmp(o->output, "-"))
    {
        if (o->path && !strcmp(o->path, o->output))
        { fprintf(stderr, "termage: input and output paths must differ\n"); result = 1; goto done; }
        output = cli_open(o->output, "wb");
        if (!output) { fprintf(stderr, "termage: %s: %s\n", o->output, strerror(errno)); result = 1; goto done; }
        config.write_fd = -1; config.write_fn = output_write; config.write_user_data = output;
    }
    env_protocol = getenv("TERMAGE_PROTOCOL");
    /* Redirected auto output has a deterministic text fallback. Explicit
     * environment or CLI renderer choices remain honored by the library. */
    if (!terminal && !config.protocol_override &&
        (!env_protocol || equal_ci(env_protocol,"auto")))
        config.protocol_override = TERMAGE_PROTOCOL_HALFBLOCK;
    status = termage_context_create(&ctx, &config);
    if (status != TERMAGE_STATUS_OK) { result = report_status("create context", status); goto done; }
    status = termage_detect(ctx, probe);
    if (status != TERMAGE_STATUS_OK && terminal && !config.protocol_override)
    {
        termage_context_destroy(ctx); ctx = NULL;
        config.protocol_override = TERMAGE_PROTOCOL_HALFBLOCK;
        status = termage_context_create(&ctx, &config);
        if (status == TERMAGE_STATUS_OK) status = termage_detect(ctx, -1);
    }
    if (status != TERMAGE_STATUS_OK) { result = report_status("detect terminal", status); goto done; }
    (void)termage_context_get_protocol(ctx, &protocol);
    if (protocol == TERMAGE_PROTOCOL_NONE)
    { fprintf(stderr, "termage: no renderer resolved\n"); result = 1; goto done; }
    if (o->has_origin)
    {
        status = termage_set_origin(ctx, &o->origin);
        if (status != TERMAGE_STATUS_OK) { result = report_status("set origin", status); goto done; }
    }
    if (o->command == CLI_CLEAR)
    {
        status = termage_clear_screen(ctx);
        if (status == TERMAGE_STATUS_OK) status = termage_flush(ctx);
        if (status != TERMAGE_STATUS_OK) result = report_status("clear", status);
    }
    else if (o->command == CLI_PLAY)
        result = play_animation(ctx, o, data, size);
    else if (o->command == CLI_STREAM)
        result = stream_raw(ctx, o);
    else
    {
        status = load_image(ctx, o->format, data, size, &image);
        if (status != TERMAGE_STATUS_OK) { result = report_status("load image", status); goto done; }
        if (terminal && !o->has_origin) { if (putchar('\n') == EOF || fflush(stdout)) { result = 1; goto done; } }
        status = termage_draw(ctx, image, &o->placement);
        if (status == TERMAGE_STATUS_OK) status = termage_flush(ctx);
        if (status != TERMAGE_STATUS_OK) { result = report_status("draw image", status); goto done; }
        if (terminal && !o->has_origin && (putchar('\n') == EOF || fflush(stdout))) { result = 1; goto done; }
        /* Context teardown deletes Kitty image IDs. Leave the successful
         * viewer context to process exit so the displayed image persists,
         * matching samples/c/showpng.c. */
        keep_kitty = protocol == TERMAGE_PROTOCOL_KITTY_GRAPHICS;
    }
done:
    termage_image_destroy(image);
    if (!keep_kitty) termage_context_destroy(ctx);
    free(data);
    if (output && fclose(output) != 0 && !result)
    { fprintf(stderr, "termage: output close failed\n"); result = 1; }
    if (ferror(stdout) && !result) result = 1;
    return result;
}
