#define _POSIX_C_SOURCE 200809L

#include "test_cleanup.h"
#include "core.h"
#include "termage.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CHECK(cond)                                                                                \
    do                                                                                             \
    {                                                                                              \
        if (!(cond))                                                                               \
        {                                                                                          \
            fprintf(stderr, "FAIL: %s:%d: %s\n", __FILE__, __LINE__, #cond);                       \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

static int CaptureWrite(void *userData, const void *data, size_t size)
{
    (void)userData;
    (void)data;
    (void)size;
    return 0;
}

static int ExpectInvalid(const termage_config *config)
{
    termage_context *context = (termage_context *)0x1;
    termage_status status;

    status = termage_context_create(&context, config);
    if (status != TERMAGE_STATUS_INVALID_ARGUMENT)
    {
        fprintf(stderr, "FAIL: expected INVALID_ARGUMENT, got %s\n", termage_status_string(status));
        if (context != NULL && context != (termage_context *)0x1)
        {
            termage_context_destroy(context);
        }
        return 1;
    }
    if (context != NULL)
    {
        fprintf(stderr, "FAIL: context not left NULL on invalid config\n");
        if (context != (termage_context *)0x1)
        {
            termage_context_destroy(context);
        }
        return 1;
    }
    return 0;
}

static int TestFlushRetainsOnlyUnwrittenBytes(void)
{
    int pipeFds[2];
    int flags;
    termage_config config;
    termage_context *publicContext = NULL;
    Context *context;
    uint8_t *payload;
    size_t payloadSize = 128U * 1024U;
    uint8_t drain[4096];
    size_t drained = 0U;
    termage_status status;

    CHECK(pipe(pipeFds) == 0);
    flags = fcntl(pipeFds[1], F_GETFL, 0);
    CHECK(flags >= 0);
    CHECK(fcntl(pipeFds[1], F_SETFL, flags | O_NONBLOCK) == 0);

    memset(&config, 0, sizeof config);
    config.write_fd = pipeFds[1];
    CHECK(termage_context_create(&publicContext, &config) == TERMAGE_STATUS_OK);
    context = (Context *)publicContext;
    payload = malloc(payloadSize);
    CHECK(payload != NULL);
    memset(payload, 0xA5, payloadSize);
    CHECK(Context_Emit(context, payload, payloadSize) == TERMAGE_STATUS_OK);

    status = Context_Flush(context);
    CHECK(status == TERMAGE_STATUS_IO);
    CHECK(context->emitBuffer.count > 0U);
    CHECK(context->emitBuffer.count < payloadSize);
    CHECK(memcmp(context->emitBuffer.data, payload + (payloadSize - context->emitBuffer.count),
                 context->emitBuffer.count)
          == 0);

    flags = fcntl(pipeFds[0], F_GETFL, 0);
    CHECK(flags >= 0);
    CHECK(fcntl(pipeFds[0], F_SETFL, flags | O_NONBLOCK) == 0);
    while (read(pipeFds[0], drain, sizeof drain) > 0)
    {
        /* Make room for the preserved suffix on the retry. */
    }

    /* The nonblocking pipe is empty now; the second flush must send only the
     * suffix which the first write did not accept. */
    CHECK(Context_Flush(context) == TERMAGE_STATUS_OK);
    CHECK(context->emitBuffer.count == 0U);

    while (read(pipeFds[0], drain, sizeof drain) > 0)
    {
        drained += sizeof drain;
    }
    CHECK(drained > 0U);

    free(payload);
    termage_context_destroy(publicContext);
    close(pipeFds[0]);
    close(pipeFds[1]);
    return 0;
}

static int TestSixelScrollerContextPolicy(void)
{
    termage_context *context = NULL;

    CHECK(setenv("TERM", "screen-256color", 1) == 0);
    CHECK(unsetenv("TMUX") == 0);
    CHECK(unsetenv("STY") == 0);
    CHECK(termage_context_create(&context, NULL) == TERMAGE_STATUS_OK);
    CHECK(((Context *)context)->sixelIsScroller);
    CHECK(setenv("TERM", "xterm-256color", 1) == 0);
    CHECK(((Context *)context)->sixelIsScroller);
    termage_context_destroy(context);

    context = NULL;
    CHECK(setenv("TERM", "xterm-256color", 1) == 0);
    CHECK(setenv("TMUX", "present", 1) == 0);
    CHECK(termage_context_create(&context, NULL) == TERMAGE_STATUS_OK);
    CHECK(((Context *)context)->sixelIsScroller);
    termage_context_destroy(context);

    CHECK(setenv("TERM", "xterm-256color", 1) == 0);
    CHECK(setenv("TMUX", "", 1) == 0);
    CHECK(setenv("STY", "present", 1) == 0);
    CHECK(termage_context_create(&context, NULL) == TERMAGE_STATUS_OK);
    CHECK(((Context *)context)->sixelIsScroller);
    termage_context_destroy(context);

    CHECK(setenv("TERM", "xterm-256color", 1) == 0);
    CHECK(unsetenv("TMUX") == 0);
    CHECK(unsetenv("STY") == 0);
    CHECK(termage_context_create(&context, NULL) == TERMAGE_STATUS_OK);
    CHECK(!((Context *)context)->sixelIsScroller);
    termage_context_destroy(context);
    return 0;
}

static int TestKittyContextPolicy(void)
{
    int result = 1;
    termage_context *context = NULL;
    FILE *warningFile = NULL;
    int savedStderr = -1;
    char warning[256];
    size_t warningLength;

    unsetenv("TERMAGE_KITTY_GRAPHICS_PAYLOAD");
    unsetenv("TERMAGE_KITTY_GRAPHICS_PNG_THRESHOLD");
    unsetenv("SSH_TTY");
    unsetenv("SSH_CONNECTION");
    unsetenv("SSH_CLIENT");
    CHECK_CLEANUP(termage_context_create(&context, NULL) == TERMAGE_STATUS_OK);
    CHECK_CLEANUP(((Context *)context)->kittyPayloadPolicy == KittyPayloadPolicy_Auto);
    CHECK_CLEANUP(!((Context *)context)->kittySessionRemote);
    termage_context_destroy(context);
    context = NULL;

    CHECK_CLEANUP(setenv("SSH_TTY", "", 1) == 0);
    CHECK_CLEANUP(setenv("SSH_CONNECTION", "", 1) == 0);
    CHECK_CLEANUP(setenv("SSH_CLIENT", "", 1) == 0);
    CHECK_CLEANUP(termage_context_create(&context, NULL) == TERMAGE_STATUS_OK);
    CHECK_CLEANUP(!((Context *)context)->kittySessionRemote);
    termage_context_destroy(context);
    context = NULL;
    unsetenv("SSH_TTY");
    unsetenv("SSH_CONNECTION");
    unsetenv("SSH_CLIENT");

    CHECK_CLEANUP(setenv("SSH_TTY", "present", 1) == 0);
    CHECK_CLEANUP(termage_context_create(&context, NULL) == TERMAGE_STATUS_OK);
    CHECK_CLEANUP(((Context *)context)->kittySessionRemote);
    termage_context_destroy(context);
    context = NULL;
    unsetenv("SSH_TTY");
    CHECK_CLEANUP(setenv("SSH_CONNECTION", "present", 1) == 0);
    CHECK_CLEANUP(termage_context_create(&context, NULL) == TERMAGE_STATUS_OK);
    CHECK_CLEANUP(((Context *)context)->kittySessionRemote);
    termage_context_destroy(context);
    context = NULL;
    unsetenv("SSH_CONNECTION");
    CHECK_CLEANUP(setenv("SSH_CLIENT", "present", 1) == 0);
    CHECK_CLEANUP(termage_context_create(&context, NULL) == TERMAGE_STATUS_OK);
    CHECK_CLEANUP(((Context *)context)->kittySessionRemote);
    termage_context_destroy(context);
    context = NULL;
    unsetenv("SSH_CLIENT");

    CHECK_CLEANUP(setenv("TERMAGE_KITTY_GRAPHICS_PAYLOAD", "RaW", 1) == 0);
    CHECK_CLEANUP(termage_context_create(&context, NULL) == TERMAGE_STATUS_OK);
    CHECK_CLEANUP(((Context *)context)->kittyPayloadPolicy == KittyPayloadPolicy_Raw);
    termage_context_destroy(context);
    context = NULL;
    CHECK_CLEANUP(setenv("TERMAGE_KITTY_GRAPHICS_PAYLOAD", "PNG", 1) == 0);
    CHECK_CLEANUP(termage_context_create(&context, NULL) == TERMAGE_STATUS_OK);
    CHECK_CLEANUP(((Context *)context)->kittyPayloadPolicy == KittyPayloadPolicy_Png);
    termage_context_destroy(context);
    context = NULL;
    CHECK_CLEANUP(setenv("TERMAGE_KITTY_GRAPHICS_PAYLOAD", "AuTo", 1) == 0);
    CHECK_CLEANUP(termage_context_create(&context, NULL) == TERMAGE_STATUS_OK);
    CHECK_CLEANUP(((Context *)context)->kittyPayloadPolicy == KittyPayloadPolicy_Auto);
    termage_context_destroy(context);
    context = NULL;

    CHECK_CLEANUP(setenv("TERMAGE_KITTY_GRAPHICS_PAYLOAD", "invalid", 1) == 0);
    warningFile = tmpfile();
    CHECK_CLEANUP(warningFile != NULL);
    savedStderr = dup(STDERR_FILENO);
    CHECK_CLEANUP(savedStderr >= 0);
    CHECK_CLEANUP(dup2(fileno(warningFile), STDERR_FILENO) >= 0);
    CHECK_CLEANUP(termage_context_create(&context, NULL) == TERMAGE_STATUS_OK);
    CHECK_CLEANUP(fflush(stderr) == 0);
    CHECK_CLEANUP(dup2(savedStderr, STDERR_FILENO) >= 0);
    close(savedStderr);
    savedStderr = -1;
    CHECK_CLEANUP(((Context *)context)->kittyPayloadPolicy == KittyPayloadPolicy_Auto);
    termage_context_destroy(context);
    context = NULL;
    CHECK_CLEANUP(fflush(warningFile) == 0);
    CHECK_CLEANUP(fseek(warningFile, 0L, SEEK_SET) == 0);
    warningLength = fread(warning, 1U, sizeof warning - 1U, warningFile);
    warning[warningLength] = '\0';
    CHECK_CLEANUP(strstr(warning, "invalid TERMAGE_KITTY_GRAPHICS_PAYLOAD") != NULL);
    fclose(warningFile);
    warningFile = NULL;

    unsetenv("TERMAGE_KITTY_GRAPHICS_PAYLOAD");
    CHECK_CLEANUP(setenv("TERMAGE_KITTY_GRAPHICS_PNG_THRESHOLD", "0", 1) == 0);
    CHECK_CLEANUP(termage_context_create(&context, NULL) == TERMAGE_STATUS_OK);
    CHECK_CLEANUP(((Context *)context)->kittyPayloadPolicy == KittyPayloadPolicy_Raw);
    termage_context_destroy(context);
    context = NULL;
    CHECK_CLEANUP(setenv("TERMAGE_KITTY_GRAPHICS_PAYLOAD", "png", 1) == 0);
    CHECK_CLEANUP(termage_context_create(&context, NULL) == TERMAGE_STATUS_OK);
    CHECK_CLEANUP(((Context *)context)->kittyPayloadPolicy == KittyPayloadPolicy_Png);
    termage_context_destroy(context);
    context = NULL;

    unsetenv("TERMAGE_KITTY_GRAPHICS_PAYLOAD");
    unsetenv("TERMAGE_KITTY_GRAPHICS_PNG_THRESHOLD");
    result = 0;
cleanup:
    if (savedStderr >= 0)
    {
        (void)dup2(savedStderr, STDERR_FILENO);
        (void)close(savedStderr);
    }
    if (warningFile != NULL)
        fclose(warningFile);
    termage_context_destroy(context);
    return result;
}

static int TestKittyGraphicsStampLifecycle(void)
{
    Context first;
    Context second;
    Image image;
    KittyGraphicsLiveId *entry;

    memset(&first, 0, sizeof first);
    memset(&second, 0, sizeof second);
    memset(&image, 0, sizeof image);
    CHECK(Context_KittyGraphics_RegisterId(&first, 1U, &image) == TERMAGE_STATUS_OK);
    CHECK(Context_KittyGraphics_RegisterId(&second, 1U, &image) == TERMAGE_STATUS_OK);

    first.kittyGraphicsLiveIds->transmittedWidth = 12U;
    first.kittyGraphicsLiveIds->transmittedHeight = 18U;
    first.kittyGraphicsLiveIds->transmittedFormat = 32U;
    first.kittyGraphicsLiveIds->transmittedValid = true;
    second.kittyGraphicsLiveIds->transmittedWidth = 24U;
    second.kittyGraphicsLiveIds->transmittedHeight = 36U;
    second.kittyGraphicsLiveIds->transmittedFormat = 24U;
    second.kittyGraphicsLiveIds->transmittedValid = true;

    Context_KittyGraphics_InvalidateStamps(&first);
    CHECK(!first.kittyGraphicsLiveIds->transmittedValid);
    CHECK(first.kittyGraphicsLiveIds->transmittedWidth == 0U);
    CHECK(second.kittyGraphicsLiveIds->transmittedValid);
    CHECK(second.kittyGraphicsLiveIds->transmittedWidth == 24U);

    Context_KittyGraphics_DetachImage(&image);
    entry = first.kittyGraphicsLiveIds;
    CHECK(entry != NULL && entry->image == NULL);
    CHECK(!entry->transmittedValid);
    CHECK(entry->transmittedWidth == 0U && entry->transmittedHeight == 0U
          && entry->transmittedFormat == 0U);
    CHECK(second.kittyGraphicsLiveIds != NULL && second.kittyGraphicsLiveIds->image == NULL);
    Context_KittyGraphics_ClearIds(&first);
    Context_KittyGraphics_ClearIds(&second);
    return 0;
}

static int TestProtocolSetters(void)
{
    termage_config config = {0};
    termage_context *publicCtx = NULL;
    termage_protocol protocol;
    termage_image *image = NULL;
    Context *ctx;
    const uint8_t pixel[] = {1, 2, 3, 255};
    Image registered = {0};

    CHECK(termage_set_protocol_auto(NULL) == TERMAGE_STATUS_INVALID_ARGUMENT);
    CHECK(termage_set_protocol_preferred(NULL, TERMAGE_PROTOCOL_SIXEL) == TERMAGE_STATUS_INVALID_ARGUMENT);
    config.write_fd = -1;
    config.write_fn = CaptureWrite;
    config.protocol_override = TERMAGE_PROTOCOL_HALFBLOCK;
    CHECK(termage_context_create(&publicCtx, &config) == TERMAGE_STATUS_OK);
    ctx = (Context *)publicCtx;
    CHECK(termage_set_protocol_preferred(publicCtx, TERMAGE_PROTOCOL_NONE) == TERMAGE_STATUS_INVALID_ARGUMENT);
    /* Values outside the protocol range exercise API validation. */
    CHECK(termage_set_protocol_preferred(publicCtx, (termage_protocol)-1) == TERMAGE_STATUS_INVALID_ARGUMENT);
    CHECK(termage_set_protocol_preferred(publicCtx, (termage_protocol)(TERMAGE_PROTOCOL_DOT_CELL + 1)) == TERMAGE_STATUS_INVALID_ARGUMENT);
    CHECK(ctx->protocolOverride == TERMAGE_PROTOCOL_HALFBLOCK);
    CHECK(termage_set_protocol_auto(publicCtx) == TERMAGE_STATUS_OK);
    CHECK(termage_context_get_protocol(publicCtx, &protocol) == TERMAGE_STATUS_OK && protocol == TERMAGE_PROTOCOL_NONE);
    CHECK(termage_image_create_rgba(publicCtx, pixel, 1, 1, 4, &image) == TERMAGE_STATUS_OK);
    CHECK(termage_draw(publicCtx, image, NULL) == TERMAGE_STATUS_UNSUPPORTED);
    termage_image_destroy(image);
    CHECK(termage_probe_begin(publicCtx) == TERMAGE_STATUS_OK);
    CHECK(termage_set_protocol_auto(publicCtx) == TERMAGE_STATUS_INVALID_ARGUMENT);
    CHECK(termage_set_protocol_preferred(publicCtx, TERMAGE_PROTOCOL_SIXEL) == TERMAGE_STATUS_INVALID_ARGUMENT);
    CHECK(termage_probe_end(publicCtx, NULL) == TERMAGE_STATUS_OK);
    CHECK(Context_Emit(ctx, "x", 1) == TERMAGE_STATUS_OK);
    CHECK(termage_set_protocol_auto(publicCtx) == TERMAGE_STATUS_INVALID_ARGUMENT);
    CHECK(termage_set_protocol_preferred(publicCtx, TERMAGE_PROTOCOL_SIXEL) == TERMAGE_STATUS_INVALID_ARGUMENT);
    CHECK(Context_Flush(ctx) == TERMAGE_STATUS_OK);
    CHECK(Buffer_Append(&ctx->writerWrappedPending, "x", 1));
    CHECK(termage_set_protocol_auto(publicCtx) == TERMAGE_STATUS_INVALID_ARGUMENT);
    ctx->writerWrappedPending.count = 0;
    ctx->rendererSessionActive = true;
    CHECK(termage_set_protocol_auto(publicCtx) == TERMAGE_STATUS_INVALID_ARGUMENT);
    CHECK(termage_set_protocol_preferred(publicCtx, TERMAGE_PROTOCOL_SIXEL) == TERMAGE_STATUS_INVALID_ARGUMENT);
    ctx->rendererSessionActive = false;
    CHECK(Context_KittyGraphics_RegisterId(ctx, 1, &registered) == TERMAGE_STATUS_OK);
    CHECK(termage_set_protocol_auto(publicCtx) == TERMAGE_STATUS_INVALID_ARGUMENT);
    CHECK(termage_set_protocol_preferred(publicCtx, TERMAGE_PROTOCOL_SIXEL) == TERMAGE_STATUS_INVALID_ARGUMENT);
    Context_KittyGraphics_UnregisterId(ctx, 1);
    CHECK(termage_set_protocol_preferred(publicCtx, TERMAGE_PROTOCOL_SIXEL) == TERMAGE_STATUS_OK);
    CHECK(ctx->protocolPreferredSet && ctx->protocolPreferred == TERMAGE_PROTOCOL_SIXEL);
    CHECK(termage_set_protocol_auto(publicCtx) == TERMAGE_STATUS_OK);
    CHECK(!ctx->protocolPreferredSet && !ctx->protocolResolved);
    termage_context_destroy(publicCtx);
    return 0;
}

int main(void)
{
    termage_context *context = NULL;
    termage_config config;
    termage_protocol protocol = TERMAGE_PROTOCOL_KITTY_GRAPHICS;
    termage_status status;

    /* create/destroy cycle with defaults */
    status = termage_context_create(&context, NULL);
    CHECK(status == TERMAGE_STATUS_OK);
    CHECK(context != NULL);
    CHECK(termage_context_get_protocol(context, &protocol) == TERMAGE_STATUS_OK);
    CHECK(protocol == TERMAGE_PROTOCOL_NONE);
    CHECK(((Context *)context)->probeTimeoutMs == TERMAGE_DEFAULT_PROBE_TIMEOUT_MS);
    CHECK(((Context *)context)->probeTimeoutMs == 200);
    CHECK(((Context *)context)->backgroundRgba == TERMAGE_DEFAULT_BG_RGBA);
    CHECK(((Context *)context)->backgroundRgba == 0xFF000000u);
    termage_context_destroy(context);
    context = NULL;
    termage_context_destroy(NULL);

    /* defaults applied via empty config (0 timeout -> 200, 0 bg -> black) */
    memset(&config, 0, sizeof config);
    config.write_fd = -1;
    status = termage_context_create(&context, &config);
    CHECK(status == TERMAGE_STATUS_OK);
    CHECK(context != NULL);
    CHECK(termage_context_get_protocol(context, &protocol) == TERMAGE_STATUS_OK);
    CHECK(protocol == TERMAGE_PROTOCOL_NONE);
    CHECK(((Context *)context)->probeTimeoutMs == 200);
    CHECK(((Context *)context)->backgroundRgba == 0xFF000000u);
    termage_context_destroy(context);
    context = NULL;

    CHECK(TestProtocolSetters() == 0);
    CHECK(TestFlushRetainsOnlyUnwrittenBytes() == 0);
    CHECK(TestSixelScrollerContextPolicy() == 0);
    CHECK(TestKittyContextPolicy() == 0);

    /* invalid: protocol_override=99 */
    memset(&config, 0, sizeof config);
    config.write_fd = -1;
    config.protocol_override = 99;
    CHECK(ExpectInvalid(&config) == 0);

    /* invalid: color_depth_hint=13 */
    memset(&config, 0, sizeof config);
    config.write_fd = -1;
    config.color_depth_hint = 13;
    CHECK(ExpectInvalid(&config) == 0);

    /* invalid: probe_timeout_ms=-1 */
    memset(&config, 0, sizeof config);
    config.write_fd = -1;
    config.probe_timeout_ms = -1;
    CHECK(ExpectInvalid(&config) == 0);

    /* invalid: probe_timeout_ms=99999 */
    memset(&config, 0, sizeof config);
    config.write_fd = -1;
    config.probe_timeout_ms = 99999;
    CHECK(ExpectInvalid(&config) == 0);

    /* invalid: both write_fn and write_fd >= 0 */
    memset(&config, 0, sizeof config);
    config.write_fd = 1;
    config.write_fn = CaptureWrite;
    CHECK(ExpectInvalid(&config) == 0);

    /* explicit defaults: timeout 200 path and bg default */
    memset(&config, 0, sizeof config);
    config.write_fd = -1;
    config.probe_timeout_ms = 0; /* means default 200 */
    config.background_rgba = 0;  /* means default black */
    status = termage_context_create(&context, &config);
    CHECK(status == TERMAGE_STATUS_OK);
    CHECK(context != NULL);
    termage_context_destroy(context);

    CHECK(TestKittyGraphicsStampLifecycle() == 0);
    return 0;
}
