#include <node_api.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "termage.h"
#include "handle.h"
#include "context.h"

extern int termage_write_callback(void *user_data, const void *data, size_t size);

napi_value context_error(napi_env env, const char *message)
{
    napi_throw_error(env, "ERR_TERMAGE", message);
    return NULL;
}

napi_value context_undefined(napi_env env)
{
    napi_value value;
    if (napi_get_undefined(env, &value) != napi_ok)
        return NULL;
    return value;
}

int context_status(napi_env env, termage_status result)
{
    if (result == TERMAGE_STATUS_OK)
        return 1;
    context_error(env, termage_status_string(result));
    return 0;
}

void *context_unwrap(napi_env env, napi_value value)
{
    node_context *ctx = NULL;
    if (value && napi_unwrap(env, value, (void **)&ctx) == napi_ok)
        return node_handle_is(ctx, NODE_HANDLE_CONTEXT) ? ctx : NULL;
    return NULL;
}

void context_animation_release(node_context *ctx)
{
    if (!ctx)
        return;
    if (ctx->animations)
        ctx->animations--;
    if (ctx->closed && !ctx->animations && ctx->value)
    {
        int suppressed = ctx->suppress_callbacks;
        ctx->suppress_callbacks = 1;
        termage_context_destroy(ctx->value);
        ctx->suppress_callbacks = suppressed;
        ctx->value = NULL;
    }
}

termage_context *context_native(void *value)
{
    node_context *ctx = value;
    return ctx && !ctx->closed ? ctx->value : NULL;
}

static void context_finalize(napi_env env, void *data, void *hint)
{
    (void)hint;
    node_context *ctx = data;
    if (!ctx)
        return;
    ctx->closed = 1;
    if (ctx->value)
    {
        ctx->suppress_callbacks = 1;
        termage_context_destroy(ctx->value);
        ctx->suppress_callbacks = 0;
    }
    if (ctx->writer)
        napi_delete_reference(env, ctx->writer);
    free(ctx);
}

static int get_int(napi_env env, napi_value object, const char *name, int *out)
{
    napi_value value;
    napi_valuetype type;
    double converted;
    if (napi_get_named_property(env, object, name, &value) != napi_ok
        || napi_typeof(env, value, &type) != napi_ok || type == napi_undefined)
        return 1;
    if (type != napi_number || napi_get_value_double(env, value, &converted) != napi_ok)
        return 0;
    /* napi_get_value_int32 truncates fractional values and saturates NaN and
     * out-of-range numbers, so validate the exact double before narrowing. */
    if (!isfinite(converted) || converted < (double)INT32_MIN || converted > (double)INT32_MAX)
        return 0;
    int32_t converted_int = (int32_t)converted;
    if ((double)converted_int != converted)
        return 0;
    *out = (int)converted_int;
    return 1;
}

napi_value context_create(napi_env env, napi_callback_info info)
{
    size_t argc = 1;
    napi_value argv[1], options = NULL, object;
    if (napi_get_cb_info(env, info, &argc, argv, NULL, NULL) != napi_ok)
        return NULL;
    if (argc)
        options = argv[0];

    node_context *ctx = calloc(1, sizeof(*ctx));
    if (!ctx)
        return context_error(env, "out of memory");
    ctx->env = env;
    node_handle_init(&ctx->handle, NODE_HANDLE_CONTEXT);

    termage_config config;
    memset(&config, 0, sizeof(config));
    config.write_fd = -1;
    if (options)
    {
        napi_value writer;
        napi_valuetype writer_type = napi_undefined;
        if (napi_get_named_property(env, options, "write", &writer) == napi_ok
            && napi_typeof(env, writer, &writer_type) == napi_ok && writer_type == napi_function)
        {
            if (napi_create_reference(env, writer, 1, &ctx->writer) != napi_ok)
            {
                free(ctx);
                return context_error(env, "unable to retain write callback");
            }
            config.write_fn = termage_write_callback;
            config.write_user_data = ctx;
        }

        int write_fd = -1, value = 0;
        int cell_resolution = 0, cell_dither = 0, blockfit_glyphs = 0;
        if (!get_int(env, options, "writeFd", &write_fd)
            || !get_int(env, options, "probeTimeoutMs", &config.probe_timeout_ms)
            || !get_int(env, options, "protocolOverride", &config.protocol_override)
            || !get_int(env, options, "colorDepthHint", &config.color_depth_hint)
            || !get_int(env, options, "sixelDither", &config.sixel_dither)
            || !get_int(env, options, "cellResolution", &cell_resolution)
            || !get_int(env, options, "cellDither", &cell_dither)
            || !get_int(env, options, "blockfitGrid", &value)
            || !get_int(env, options, "blockfitGlyphs", &blockfit_glyphs))
        {
            context_finalize(env, ctx, NULL);
            return context_error(env, "configuration fields must be integers");
        }
        if (cell_resolution < TERMAGE_CELL_RESOLUTION_AUTO
            || cell_resolution > TERMAGE_CELL_RESOLUTION_EXTRA)
        {
            context_finalize(env, ctx, NULL);
            return context_error(env, "cellResolution is out of range");
        }
        if (cell_dither < TERMAGE_CELL_DITHER_INHERIT || cell_dither > TERMAGE_CELL_DITHER_FS)
        {
            context_finalize(env, ctx, NULL);
            return context_error(env, "cellDither is out of range");
        }
        if (blockfit_glyphs < TERMAGE_BLOCKFIT_GLYPHS_INHERIT
            || blockfit_glyphs > TERMAGE_BLOCKFIT_GLYPHS_FULL)
        {
            context_finalize(env, ctx, NULL);
            return context_error(env, "blockfitGlyphs is out of range");
        }
        config.write_fd = write_fd;
        config.blockfit_grid = value < 0 ? 0u : (uint32_t)value;
        config.cell_resolution = (termage_cell_resolution)cell_resolution;
        config.cell_dither = (termage_cell_dither)cell_dither;
        config.blockfit_glyphs = (termage_blockfit_glyphs)blockfit_glyphs;

        napi_value rgba;
        napi_valuetype rgba_type;
        if (napi_get_named_property(env, options, "backgroundRgba", &rgba) == napi_ok
            && napi_typeof(env, rgba, &rgba_type) == napi_ok && rgba_type != napi_undefined)
        {
            if (rgba_type != napi_number
                || napi_get_value_uint32(env, rgba, &config.background_rgba) != napi_ok)
            {
                context_finalize(env, ctx, NULL);
                return context_error(env, "backgroundRgba must be an unsigned 32-bit integer");
            }
        }
    }

    if (!context_status(env, termage_context_create(&ctx->value, &config)))
    {
        context_finalize(env, ctx, NULL);
        return NULL;
    }
    if (napi_create_object(env, &object) != napi_ok
        || napi_wrap(env, object, ctx, context_finalize, NULL, NULL) != napi_ok)
    {
        context_finalize(env, ctx, NULL);
        return context_error(env, "unable to create Context handle");
    }
    return object;
}

napi_value context_close(napi_env env, napi_callback_info info)
{
    napi_value self, argv[1];
    size_t argc = 1;
    if (napi_get_cb_info(env, info, &argc, argv, &self, NULL) != napi_ok)
        return NULL;
    node_context *ctx = context_unwrap(env, argc ? argv[0] : self);
    if (ctx && ctx->busy)
        return context_error(env, "Context is busy");
    if (ctx && ctx->surfaces)
        return context_error(env, "Context has open surfaces");
    if (ctx && !ctx->closed)
    {
        ctx->closed = 1;
        if (ctx->value && !ctx->animations)
        {
            ctx->suppress_callbacks = 1;
            termage_context_destroy(ctx->value);
            ctx->suppress_callbacks = 0;
            ctx->value = NULL;
        }
    }
    return context_undefined(env);
}
