#include <node_api.h>
#include "termage.h"
#include "context.h"

extern napi_value animation_init(napi_env env, napi_value exports);

#define DECLARE(name) extern napi_value name(napi_env env, napi_callback_info info)
DECLARE(image_load);
DECLARE(image_destroy);
DECLARE(context_draw);
DECLARE(context_set_origin);
DECLARE(context_get_protocol);
DECLARE(context_get_layer_caps);
DECLARE(context_set_protocol_auto);
DECLARE(context_set_protocol_preferred);
DECLARE(detect_async);
DECLARE(probe_begin);
DECLARE(probe_feed);
DECLARE(probe_end);
DECLARE(probe_passthrough);
DECLARE(surface_create);
DECLARE(surface_present);
DECLARE(surface_draw);
DECLARE(surface_configure);
DECLARE(surface_occlusions);
DECLARE(surface_layer);
DECLARE(surface_clear);
DECLARE(surface_stats);
DECLARE(surface_info);
DECLARE(surface_ack_damage);
DECLARE(surface_cell_size);
DECLARE(surface_destroy);

extern napi_value context_create(napi_env env, napi_callback_info info);
extern napi_value context_close(napi_env env, napi_callback_info info);
extern void *context_unwrap(napi_env env, napi_value value);
extern termage_context *context_native(void *value);
extern napi_value context_error(napi_env env, const char *message);
extern int context_status(napi_env env, termage_status result);
extern napi_value context_undefined(napi_env env);
extern int termage_write_callback(void *user_data, const void *data, size_t size);

static napi_value version(napi_env env, napi_callback_info info)
{
    (void)info;
    napi_value value;
    if (napi_create_string_utf8(env, termage_version(), NAPI_AUTO_LENGTH, &value) != napi_ok)
        return NULL;
    return value;
}

static napi_value flush(napi_env env, napi_callback_info info)
{
    napi_value self, argv[1];
    size_t argc = 1;
    if (napi_get_cb_info(env, info, &argc, argv, &self, NULL) != napi_ok)
        return NULL;
    node_context *state = context_unwrap(env, argc ? argv[0] : self);
    termage_context *ctx = context_native(state);
    if (!ctx)
        return context_error(env, "Context is closed");
    if (state->busy)
        return context_error(env, "Context is busy");
    return context_status(env, termage_flush(ctx)) ? context_undefined(env) : NULL;
}

static napi_value clear(napi_env env, napi_callback_info info)
{
    napi_value self, argv[1];
    size_t argc = 1;
    if (napi_get_cb_info(env, info, &argc, argv, &self, NULL) != napi_ok)
        return NULL;
    node_context *state = context_unwrap(env, argc ? argv[0] : self);
    termage_context *ctx = context_native(state);
    if (!ctx)
        return context_error(env, "Context is closed");
    if (state->busy)
        return context_error(env, "Context is busy");
    return context_status(env, termage_clear_screen(ctx)) ? context_undefined(env) : NULL;
}

static napi_value init(napi_env env, napi_value exports)
{
    napi_property_descriptor properties[] = {
        {"createContext", NULL, context_create, NULL, NULL, NULL, napi_default, NULL},
        {"close", NULL, context_close, NULL, NULL, NULL, napi_default, NULL},
        {"flush", NULL, flush, NULL, NULL, NULL, napi_default, NULL},
        {"clear", NULL, clear, NULL, NULL, NULL, napi_default, NULL},
        {"loadImage", NULL, image_load, NULL, NULL, NULL, napi_default, NULL},
        {"destroyImage", NULL, image_destroy, NULL, NULL, NULL, napi_default, NULL},
        {"draw", NULL, context_draw, NULL, NULL, NULL, napi_default, NULL},
        {"getProtocol", NULL, context_get_protocol, NULL, NULL, NULL, napi_default, NULL},
        {"getLayerCapabilities", NULL, context_get_layer_caps, NULL, NULL, NULL, napi_default, NULL},
        {"setProtocolAuto", NULL, context_set_protocol_auto, NULL, NULL, NULL, napi_default, NULL},
        {"setProtocolPreferred", NULL, context_set_protocol_preferred, NULL, NULL, NULL, napi_default, NULL},
        {"setOrigin", NULL, context_set_origin, NULL, NULL, NULL, napi_default, NULL},
        {"detect", NULL, detect_async, NULL, NULL, NULL, napi_default, NULL},
        {"probeBegin", NULL, probe_begin, NULL, NULL, NULL, napi_default, NULL},
        {"probeFeed", NULL, probe_feed, NULL, NULL, NULL, napi_default, NULL},
        {"probeEnd", NULL, probe_end, NULL, NULL, NULL, napi_default, NULL},
        {"probeReadPassthrough", NULL, probe_passthrough, NULL, NULL, NULL, napi_default, NULL},
        {"surfaceCreate", NULL, surface_create, NULL, NULL, NULL, napi_default, NULL},
        {"surfacePresent", NULL, surface_present, NULL, NULL, NULL, napi_default, NULL},
        {"surfaceDraw", NULL, surface_draw, NULL, NULL, NULL, napi_default, NULL},
        {"surfaceConfigure", NULL, surface_configure, NULL, NULL, NULL, napi_default, NULL},
        {"surfaceOcclusions", NULL, surface_occlusions, NULL, NULL, NULL, napi_default, NULL},
        {"surfaceLayer", NULL, surface_layer, NULL, NULL, NULL, napi_default, NULL},
        {"surfaceClear", NULL, surface_clear, NULL, NULL, NULL, napi_default, NULL},
        {"surfaceStats", NULL, surface_stats, NULL, NULL, NULL, napi_default, NULL},
        {"surfaceInfo", NULL, surface_info, NULL, NULL, NULL, napi_default, NULL},
        {"surfaceAckDamage", NULL, surface_ack_damage, NULL, NULL, NULL, napi_default, NULL},
        {"surfaceCellSize", NULL, surface_cell_size, NULL, NULL, NULL, napi_default, NULL},
        {"surfaceDestroy", NULL, surface_destroy, NULL, NULL, NULL, napi_default, NULL},
        {"version", NULL, version, NULL, NULL, NULL, napi_default, NULL},
    };
    if (napi_define_properties(env, exports, sizeof(properties) / sizeof(properties[0]), properties)
        != napi_ok)
        return NULL;
    return animation_init(env, exports);
}

NAPI_MODULE(NODE_GYP_MODULE_NAME, init)
