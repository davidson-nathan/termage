#include "cli.h"
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif

FILE *cli_open(const char *path, const char *mode)
{
#ifdef _WIN32
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, NULL, 0);
    wchar_t *wide;
    FILE *file;
    if (!n || !(wide = malloc((size_t)n * sizeof *wide))) return NULL;
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, n))
    { free(wide); return NULL; }
    file = _wfopen(wide, strcmp(mode, "rb") == 0 ? L"rb" : L"wb");
    free(wide);
    return file;
#else
    return fopen(path, mode);
#endif
}

static int number(const char *s, uint32_t max, uint32_t *out)
{
    uint64_t value = 0;
    if (!s || !*s) return 0;
    for (; *s; ++s)
    {
        if (*s < '0' || *s > '9') return 0;
        value = value * 10U + (unsigned)(*s - '0');
        if (value > max) return 0;
    }
    *out = (uint32_t)value;
    return 1;
}

static int tuple(const char *s, char separator, uint32_t *values, size_t count)
{
    size_t i;
    char part[16];
    for (i = 0; i < count; ++i)
    {
        const char *end = strchr(s, separator);
        size_t len = end ? (size_t)(end - s) : strlen(s);
        if ((i + 1U < count) != (end != NULL) || len >= sizeof part) return 0;
        memcpy(part, s, len); part[len] = 0;
        if (!number(part, UINT32_MAX, &values[i])) return 0;
        if (end) s = end + 1;
    }
    return 1;
}

static int parse_boolean(const char *s, int *out)
{
    if (!strcmp(s, "true") || !strcmp(s, "on") || !strcmp(s, "1")) { *out = 1; return 1; }
    if (!strcmp(s, "false") || !strcmp(s, "off") || !strcmp(s, "0")) { *out = 0; return 1; }
    return 0;
}

static int renderer(const char *s, int *out)
{
    static const char *const names[] = {"auto", "halfblock", "sixel", "iterm2", "kitty", "blockfit", "dotcell"};
    size_t i;
    for (i = 0; i < sizeof names / sizeof names[0]; ++i)
        if (!strcmp(s, names[i])) { *out = (int)i; return 1; }
    return 0;
}

static int choice(const char *s, const char *const *names, size_t count, int *out)
{
    size_t i;
    for (i = 0; i < count; ++i)
        if (!strcmp(s, names[i])) { *out = (int)i; return 1; }
    return 0;
}

/* All configuration sources share the same validation and assignment path. */
static int setting(CliOptions *o, const char *key, const char *v)
{
    uint32_t n, a[4];
    int b, c;
    static const char *const res[] = {"auto", "low", "medium", "high", "extra"};
    static const char *const dith[] = {"auto", "off", "fs"};
    static const char *const glyphs[] = {"auto", "minimal", "standard", "full"};
    static const char *const horizontal[] = {"left", "center", "right"};
    static const char *const vertical[] = {"top", "center", "bottom"};
    static const char *const layers[] = {"above-text", "behind-text", "behind-background"};
    static const char *const formats[] = {"auto", "png", "jpeg", "webp", "gif", "qoi", "svg"};
#define KEY(k) (!strcmp(key, k))
    if (KEY("renderer")) return renderer(v, &o->config.protocol_override);
    if (KEY("cols") || KEY("rows"))
    {
        if (!number(v, TERMAGE_MAX_IMAGE_DIMENSION, &n) || !n) return 0;
        if (KEY("cols")) o->placement.cols = n; else o->placement.rows = n;
    }
    else if (KEY("probe-timeout"))
    {
        if (!number(v, 10000, &n)) return 0;
        o->config.probe_timeout_ms = (int)n;
    }
    else if (KEY("depth"))
    {
        if (!number(v, 256, &n) || (n != 0 && n != 16 && n != 24 && n != 256)) return 0;
        o->config.color_depth_hint = (int)n;
    }
    else if (KEY("background"))
    {
        size_t i;
        n = 0;
        if (*v == '#') ++v;
        if (strlen(v) != 8) return 0;
        for (i = 0; i < 8; ++i)
        {
            unsigned char ch = (unsigned char)v[i];
            if (!isxdigit(ch)) return 0;
            n = (n << 4U) | (uint32_t)(isdigit(ch) ? ch - '0' : tolower(ch) - 'a' + 10);
        }
        o->config.background_rgba = (n >> 8U) | (n << 24U);
    }
    else if (KEY("cell-resolution"))
    {
        if (!choice(v, res, 5, &c)) return 0;
        o->config.cell_resolution = (termage_cell_resolution)c;
    }
    else if (KEY("cell-dither"))
    {
        if (!choice(v, dith, 3, &c)) return 0;
        o->config.cell_dither = (termage_cell_dither)c;
    }
    else if (KEY("blockfit-grid"))
    {
        if (!number(v, 8, &n) || (n != 0 && n != 2 && n != 4 && n != 8)) return 0;
        o->config.blockfit_grid = n;
    }
    else if (KEY("blockfit-glyphs"))
    {
        if (!choice(v, glyphs, 4, &c)) return 0;
        o->config.blockfit_glyphs = (termage_blockfit_glyphs)c;
    }
    else if (KEY("sixel-dither") || KEY("stretch") || KEY("no-probe") ||
             KEY("preserve-cursor") || KEY("sync-output") || KEY("json") || KEY("dither"))
    {
        if (!parse_boolean(v, &b)) return 0;
        if (KEY("sixel-dither")) o->config.sixel_dither = b;
        else if (KEY("stretch")) o->placement.preserve_aspect = !b;
        else if (KEY("no-probe")) o->no_probe = b;
        else if (KEY("preserve-cursor")) { o->origin.preserve_cursor = b; o->has_origin = 1; }
        else if (KEY("sync-output")) { o->origin.synchronized_output = b; o->has_origin = 1; }
        else if (KEY("json")) o->json = b;
        else { o->config.sixel_dither = b; o->config.cell_dither = b ? TERMAGE_CELL_DITHER_FS : TERMAGE_CELL_DITHER_OFF; }
    }
    else if (KEY("halign"))
    {
        if (!choice(v, horizontal, 3, &c)) return 0;
        o->placement.halign = c - 1;
    }
    else if (KEY("valign"))
    {
        if (!choice(v, vertical, 3, &c)) return 0;
        o->placement.valign = c - 1;
    }
    else if (KEY("layer"))
    {
        if (!choice(v, layers, 3, &c)) return 0;
        o->placement.layer.plane = (termage_layer_plane)c;
    }
    else if (KEY("order"))
    {
        if (!number(v, UINT32_MAX, &o->placement.layer.order)) return 0;
    }
    else if (KEY("offset"))
    {
        if (!tuple(v, 'x', a, 2)) return 0;
        o->placement.offset_x_px = a[0]; o->placement.offset_y_px = a[1];
    }
    else if (KEY("origin"))
    {
        if (!tuple(v, ',', a, 2)) return 0;
        o->origin.col = a[0]; o->origin.row = a[1]; o->has_origin = 1;
    }
    else if (KEY("padding"))
    {
        if (!tuple(v, ',', a, 4)) return 0;
        o->placement.padding.top = a[0]; o->placement.padding.right = a[1];
        o->placement.padding.bottom = a[2]; o->placement.padding.left = a[3];
    }
    else if (KEY("width") || KEY("height"))
    {
        if (!number(v, TERMAGE_MAX_IMAGE_DIMENSION, &n) || !n) return 0;
        if (KEY("width")) o->width = n; else o->height = n;
    }
    else if (KEY("fps"))
    {
        if (!number(v, 1000, &n) || !n) return 0;
        o->fps = n;
    }
    else if (KEY("pixel-format"))
    {
        static const char *const formats_raw[] = {"rgb24", "rgba32", "bgra32"};
        if (!choice(v, formats_raw, 3, &c)) return 0;
        o->pixel_format = (termage_pixel_format)(c + 1);
    }
    else if (KEY("queue-depth"))
    {
        if (!number(v, 4096, &n) || !n) return 0;
        o->animation.queue_depth = n;
    }
    else if (KEY("working-set-mib"))
    {
        if (!number(v, 4095, &n) || !n) return 0;
        o->animation.working_set_bytes = n * 1024U * 1024U;
    }
    else if (KEY("prepared-depth"))
    {
        if (!number(v, 2, &o->animation.prepared_queue_depth)) return 0;
    }
    else if (KEY("max-lateness-ms"))
    {
        if (!number(v, UINT32_MAX, &n)) return 0;
        o->animation.max_lateness_ns = (uint64_t)n * 1000000U;
    }
    else if (KEY("drop-policy"))
    {
        static const char *const policies[] = {"oldest", "late", "backpressure"};
        if (!choice(v, policies, 3, &c)) return 0;
        o->animation.drop_policy = (termage_animation_drop_policy)c;
    }
    else if (KEY("cell-size"))
    {
        uint32_t dims[2];
        if (strlen(v) >= sizeof o->cell_size || !tuple(v, 'x', dims, 2) || !dims[0] || !dims[1])
            return 0;
        /* The length was checked above. */
        strcpy(o->cell_size, v);
    }
    else if (KEY("kitty-payload") || KEY("kitty-zlib-level") || KEY("kitty-verbose") ||
             KEY("exif") || KEY("windows-output"))
    {
        static const char *const payload[] = {"auto", "raw", "png"};
        static const char *const levels[] = {"1","2","3","4","5","6","7","8","9"};
        static const char *const switches[] = {"on","off"};
        static const char *const windows[] = {"auto","native","vt"};
        char *dest;
        if (KEY("kitty-payload"))
        { if (!choice(v, payload, 3, &c)) return 0; dest = o->kitty_payload; }
        else if (KEY("kitty-zlib-level"))
        { if (!choice(v, levels, sizeof levels / sizeof levels[0], &c)) return 0; dest = o->kitty_zlib; }
        else if (KEY("windows-output"))
        { if (!choice(v, windows, 3, &c)) return 0; dest = o->windows_output; }
        else
        {
            if (!choice(v, switches, 2, &c)) return 0;
            /* Store the switch as a one-character string for the environment setting. */
            if (KEY("kitty-verbose")) { strcpy(o->kitty_verbose, c == 0 ? "1" : "0"); return 1; }
            dest = o->exif;
        }
        /* choice accepts only the short literals above, which fit the 64-byte fields. */
        strcpy(dest, v);
    }
    else if (KEY("loops")) return number(v, UINT32_MAX, &o->loops);
    else if (KEY("format"))
    {
        if (!choice(v, formats, 7, &c)) return 0;
        o->format = formats[c];
    }
    else if (KEY("output"))
    {
        if (!*v || strlen(v) >= sizeof o->output) return 0;
        /* The length was checked above. */
        strcpy(o->output, v);
    }
    else return 0;
#undef KEY
    return 1;
}

static char *trim(char *s)
{
    size_t n;
    while (isspace((unsigned char)*s)) ++s;
    n = strlen(s);
    while (n && isspace((unsigned char)s[n - 1])) s[--n] = 0;
    return s;
}

static int load_config(CliOptions *o, const char *path)
{
    FILE *f = cli_open(path, "rb");
    char line[4096];
    unsigned line_no = 0;
    if (!f) { fprintf(stderr, "termage: cannot open config %s: %s\n", path, strerror(errno)); return 1; }
    while (fgets(line, sizeof line, f))
    {
        char *key, *value, *eq;
        ++line_no;
        if (!strchr(line, '\n') && !feof(f))
        { fprintf(stderr, "termage: config line %u too long\n", line_no); fclose(f); return 2; }
        key = trim(line);
        if (!*key || *key == '#') continue;
        eq = strchr(key, '=');
        if (!eq) { fprintf(stderr, "termage: expected key=value at %s:%u\n", path, line_no); fclose(f); return 2; }
        *eq = 0; key = trim(key); value = trim(eq + 1);
        if (!setting(o, key, value))
        { fprintf(stderr, "termage: invalid setting %s at %s:%u\n", key, path, line_no); fclose(f); return 2; }
    }
    if (ferror(f)) { fprintf(stderr, "termage: error reading %s\n", path); fclose(f); return 1; }
    fclose(f);
    return 0;
}

int cli_parse(int argc, char **argv, CliOptions *o)
{
    int i, positional = 0, end_options = 0, command_seen = 0;
    termage_animation_options animation = TERMAGE_ANIMATION_OPTIONS_INIT;
    memset(o, 0, sizeof *o);
    o->config.write_fd = 1;
    o->placement.preserve_aspect = 1;
    o->format = "auto"; o->loops = 1;
    o->fps = 30; o->pixel_format = TERMAGE_PIXFMT_RGBA32;
    o->animation = animation; o->animation.queue_depth = 1;
    strcpy(o->output, "-");
    /* Load the single config file first, so command-line options always win. */
    for (i = 1; i < argc; ++i)
    {
        if (!strcmp(argv[i], "--")) break;
        if (!strcmp(argv[i], "--config") || !strncmp(argv[i], "--config=", 9))
        {
            const char *path = argv[i][8] == '=' ? argv[i] + 9 : (i + 1 < argc ? argv[++i] : NULL);
            if (!path || !*path || o->config_path) { fprintf(stderr, "termage: --config requires one path\n"); return 2; }
            o->config_path = path;
            { int rc = load_config(o, path); if (rc) return rc; }
        }
    }
    for (i = 1; i < argc; ++i)
    {
        const char *arg = argv[i];
        if (!end_options && !strcmp(arg, "--")) { end_options = 1; continue; }
        if (!end_options && (!strcmp(arg, "--help") || !strcmp(arg, "-h")))
        { o->command = CLI_HELP; return 0; }
        if (!end_options && !strcmp(arg, "--version")) { o->command = CLI_VERSION; return 0; }
        if (!end_options && (!strcmp(arg, "--config") || !strncmp(arg, "--config=", 9)))
        { if (!strcmp(arg, "--config")) ++i; continue; }
        if (!end_options && !strncmp(arg, "--", 2))
        {
            char key[64];
            const char *eq = strchr(arg + 2, '=');
            const char *value;
            size_t len = eq ? (size_t)(eq - (arg + 2)) : strlen(arg + 2);
            if (!len || len >= sizeof key) goto invalid;
            memcpy(key, arg + 2, len); key[len] = 0;
            if (eq) value = eq + 1;
            else if (!strcmp(key, "stretch") || !strcmp(key, "no-probe") || !strcmp(key, "json") ||
                     !strcmp(key, "dither") || !strcmp(key, "sixel-dither") ||
                     !strcmp(key, "preserve-cursor") || !strcmp(key, "sync-output")) value = "true";
            else { if (++i >= argc) goto invalid; value = argv[i]; }
            if (!setting(o, key, value)) goto invalid;
            continue;
        }
        if (!command_seen)
        {
            command_seen = 1;
            if (!strcmp(arg, "image")) o->command = CLI_IMAGE;
            else if (!strcmp(arg, "play")) o->command = CLI_PLAY;
            else if (!strcmp(arg, "stream")) o->command = CLI_STREAM;
            else if (!strcmp(arg, "info")) o->command = CLI_INFO;
            else if (!strcmp(arg, "detect")) o->command = CLI_DETECT;
            else if (!strcmp(arg, "doctor")) o->command = CLI_DOCTOR;
            else if (!strcmp(arg, "clear")) o->command = CLI_CLEAR;
            else if (!strcmp(arg, "config"))
            {
                if (++i >= argc) goto invalid;
                if (!strcmp(argv[i], "check")) o->command = CLI_CONFIG_CHECK;
                else if (!strcmp(argv[i], "show")) o->command = CLI_CONFIG_SHOW;
                else goto invalid;
            }
            else if (!strcmp(arg, "help")) { o->command = CLI_HELP; }
            else if (!strcmp(arg, "version")) { o->command = CLI_VERSION; }
            else goto invalid;
        }
        else
        {
            if (positional++ || (o->command != CLI_IMAGE && o->command != CLI_PLAY &&
                                 o->command != CLI_STREAM && o->command != CLI_INFO))
                goto invalid;
            o->path = arg;
        }
    }
    if (!command_seen) o->command = CLI_HELP;
    if ((o->command == CLI_IMAGE || o->command == CLI_PLAY || o->command == CLI_STREAM ||
         o->command == CLI_INFO) && !o->path)
    { fprintf(stderr, "termage: this command requires a file (use - for stdin)\n"); return 2; }
    if (o->command == CLI_STREAM && (!o->width || !o->height ||
        (uint64_t)o->width * o->height > TERMAGE_MAX_IMAGE_PIXELS))
    { fprintf(stderr, "termage: stream requires valid --width and --height\n"); return 2; }
    {
        uint64_t horizontal = (uint64_t)o->placement.padding.left + o->placement.padding.right;
        uint64_t vertical = (uint64_t)o->placement.padding.top + o->placement.padding.bottom;
        if ((horizontal && (!o->placement.cols || horizontal >= o->placement.cols)) ||
            (vertical && (!o->placement.rows || vertical >= o->placement.rows)))
        { fprintf(stderr, "termage: padding requires a larger explicit size on each padded axis\n"); return 2; }
    }
    return 0;
invalid:
    fprintf(stderr, "termage: invalid argument: %s (try --help)\n", i < argc ? argv[i] : "(missing value)");
    return 2;
}
