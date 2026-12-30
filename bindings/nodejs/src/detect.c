#include <node_api.h>
#include <stdlib.h>
#include "termage.h"
#include "handle.h"
typedef struct node_context
{
    node_handle handle;
    napi_env env;
    napi_ref writer;
    termage_context *value;
    int closed;
    int busy;
    unsigned int surfaces;
    unsigned int animations;
    int suppress_callbacks;
    void *deferred_surfaces;
    void *deferred_animations;
} node_context;
typedef struct detect_job
{
    napi_env env;
    napi_async_work work;
    napi_deferred deferred;
    napi_ref owner;
    node_context *ctx;
    int fd;
    termage_status status;
} detect_job;
extern void *context_unwrap(napi_env, napi_value);
extern termage_context *context_native(void *);
extern napi_value context_error(napi_env, const char *);
extern int context_status(napi_env, termage_status);
extern napi_value context_undefined(napi_env);
extern void surface_flush_deferred(node_context *);
extern void animation_flush_deferred(node_context *);

static napi_value args(napi_env env, napi_callback_info info, napi_value *a, size_t *n)
{
    if (napi_get_cb_info(env, info, n, a, NULL, NULL) != napi_ok)
        return NULL;
    return a[0];
}
napi_value context_draw(napi_env env, napi_callback_info info)
{
    napi_value a[3];
    size_t n = 3;
    if (napi_get_cb_info(env, info, &n, a, NULL, NULL) != napi_ok || n < 2)
        return context_error(env, "draw requires Context and Image");
    node_context *c = context_unwrap(env, a[0]);
    termage_context *ctx = context_native(c);
    if (!ctx)
        return context_error(env, "Context is closed");
    if (c->busy)
        return context_error(env, "Context is busy");
    extern void *image_unwrap(napi_env, napi_value);
    termage_image *image = image_unwrap(env, a[1]);
    if (!image)
        return context_error(env, "invalid Image");
    termage_placement p = {0};
    p.preserve_aspect = 1;
    if (n > 2)
    {
        int32_t x;
        uint32_t u;
        bool b;
        napi_value q;
#define GETU(name, field)                                                                          \
    if (napi_get_named_property(env, a[2], name, &q) == napi_ok                                    \
        && napi_get_value_uint32(env, q, &u) == napi_ok)                                           \
    p.field = u
        GETU("cols", cols);
        GETU("rows", rows);
        GETU("offsetXPx", offset_x_px);
        GETU("offsetYPx", offset_y_px);
        if (napi_get_named_property(env, a[2], "preserveAspect", &q) == napi_ok
            && napi_get_value_bool(env, q, &b) == napi_ok)
            p.preserve_aspect = b;
        if (napi_get_named_property(env, a[2], "hAlign", &q) == napi_ok
            && napi_get_value_int32(env, q, &x) == napi_ok)
            p.halign = x;
        if (napi_get_named_property(env, a[2], "vAlign", &q) == napi_ok
            && napi_get_value_int32(env, q, &x) == napi_ok)
            p.valign = x;
#undef GETU
    }
    return context_status(env, termage_draw(ctx, image, n > 2 ? &p : NULL)) ? context_undefined(env)
                                                                            : NULL;
}
napi_value context_get_protocol(napi_env env, napi_callback_info info)
{
    napi_value a[1], value;
    size_t n = 1;
    termage_protocol protocol;
    node_context *c;
    termage_context *ctx;
    if (napi_get_cb_info(env, info, &n, a, NULL, NULL) != napi_ok || !n)
        return context_error(env, "getProtocol requires Context");
    c = context_unwrap(env, a[0]);
    ctx = context_native(c);
    if (!ctx)
        return context_error(env, "Context is closed");
    if (c->busy)
        return context_error(env, "Context is busy");
    if (!context_status(env, termage_context_get_protocol(ctx, &protocol)))
        return NULL;
    if (napi_create_int32(env, protocol, &value) != napi_ok)
        return NULL;
    return value;
}

napi_value context_get_layer_caps(napi_env env, napi_callback_info info)
{
    napi_value a[1], value;
    size_t n = 1;
    uint32_t caps;
    if (napi_get_cb_info(env, info, &n, a, NULL, NULL) != napi_ok || !n)
        return context_error(env, "getLayerCapabilities requires Context");
    node_context *c = context_unwrap(env, a[0]);
    termage_context *ctx = context_native(c);
    if (!ctx || c->busy)
        return context_error(env, "Context is closed or busy");
    if (!context_status(env, termage_context_get_layer_caps(ctx, &caps)))
        return NULL;
    return napi_create_uint32(env, caps, &value) == napi_ok ? value : NULL;
}

static napi_value set_protocol(napi_env env, napi_callback_info info, int preferred)
{
    napi_value a[2];
    size_t n = 2;
    int32_t protocol;
    node_context *c;
    termage_context *ctx;
    termage_status status;
    if (napi_get_cb_info(env, info, &n, a, NULL, NULL) != napi_ok || n < (preferred ? 2U : 1U))
        return context_error(env, "protocol setter requires Context and protocol when preferred");
    c = context_unwrap(env, a[0]);
    ctx = context_native(c);
    if (!ctx)
        return context_error(env, "Context is closed");
    if (c->busy)
        return context_error(env, "Context is busy");
    if (preferred)
    {
        double number;
        if (napi_get_value_double(env, a[1], &number) != napi_ok
            || napi_get_value_int32(env, a[1], &protocol) != napi_ok || number != (double)protocol)
            return context_error(env, "invalid argument");
        status = termage_set_protocol_preferred(ctx, (termage_protocol)protocol);
    }
    else
        status = termage_set_protocol_auto(ctx);
    return context_status(env, status) ? context_undefined(env) : NULL;
}

napi_value context_set_protocol_auto(napi_env env, napi_callback_info info)
{
    return set_protocol(env, info, 0);
}

napi_value context_set_protocol_preferred(napi_env env, napi_callback_info info)
{
    return set_protocol(env, info, 1);
}

napi_value context_set_origin(napi_env env, napi_callback_info info)
{
    napi_value a[2], q;
    size_t n = 2;
    if (napi_get_cb_info(env, info, &n, a, NULL, NULL) != napi_ok || !n)
        return context_error(env, "setOrigin requires Context");
    node_context *c = context_unwrap(env, a[0]);
    termage_context *ctx = context_native(c);
    if (!ctx)
        return context_error(env, "Context is closed");
    if (c->busy)
        return context_error(env, "Context is busy");
    if (n < 2)
        return context_status(env, termage_set_origin(ctx, NULL)) ? context_undefined(env) : NULL;
    termage_origin o = {0};
    uint32_t u;
    bool b;
    if (napi_get_named_property(env, a[1], "col", &q) == napi_ok
        && napi_get_value_uint32(env, q, &u) == napi_ok)
        o.col = u;
    if (napi_get_named_property(env, a[1], "row", &q) == napi_ok
        && napi_get_value_uint32(env, q, &u) == napi_ok)
        o.row = u;
    if (napi_get_named_property(env, a[1], "preserveCursor", &q) == napi_ok
        && napi_get_value_bool(env, q, &b) == napi_ok)
        o.preserve_cursor = b;
    if (napi_get_named_property(env, a[1], "synchronizedOutput", &q) == napi_ok
        && napi_get_value_bool(env, q, &b) == napi_ok)
        o.synchronized_output = b;
    return context_status(env, termage_set_origin(ctx, &o)) ? context_undefined(env) : NULL;
}
static void run(napi_env env, void *data)
{
    (void)env;
    detect_job *j = data;
    j->status = termage_detect(j->ctx->value, j->fd);
}
static void complete(napi_env env, napi_status status, void *data)
{
    detect_job *j = data;
    j->ctx->busy = 0;
    surface_flush_deferred(j->ctx);
    animation_flush_deferred(j->ctx);
    if (status != napi_ok || j->status != TERMAGE_STATUS_OK)
    {
        napi_value message, error;
        const char *text =
            status != napi_ok ? "detection worker failed" : termage_status_string(j->status);
        napi_create_string_utf8(env, text, NAPI_AUTO_LENGTH, &message);
        napi_create_error(env, NULL, message, &error);
        napi_reject_deferred(env, j->deferred, error);
    }
    else
    {
        napi_value v;
        napi_create_int32(env, 0, &v);
        napi_resolve_deferred(env, j->deferred, v);
    }
    napi_delete_reference(env, j->owner);
    napi_delete_async_work(env, j->work);
    free(j);
}
napi_value detect_async(napi_env env, napi_callback_info info)
{
    napi_value a[2], promise, name;
    size_t n = 2;
    if (napi_get_cb_info(env, info, &n, a, NULL, NULL) != napi_ok || !n)
        return context_error(env, "detect requires Context");
    node_context *ctx = context_unwrap(env, a[0]);
    if (!context_native(ctx))
        return context_error(env, "Context is closed");
    if (ctx->busy)
        return context_error(env, "Context is busy");
    if (ctx->writer)
        return context_error(env, "asynchronous detection cannot use a JavaScript write callback");
    int32_t fd = 0;
    if (n > 1 && napi_get_value_int32(env, a[1], &fd) != napi_ok)
        return context_error(env, "fd must be an integer");
    detect_job *j = calloc(1, sizeof(*j));
    if (!j)
        return context_error(env, "out of memory");
    j->env = env;
    j->ctx = ctx;
    j->fd = fd;
    if (napi_create_promise(env, &j->deferred, &promise) != napi_ok)
    {
        free(j);
        return context_error(env, "unable to queue detection");
    }
    if (napi_create_reference(env, a[0], 1, &j->owner) != napi_ok
        || napi_create_string_utf8(env, "termage.detect", NAPI_AUTO_LENGTH, &name) != napi_ok
        || napi_create_async_work(env, NULL, name, run, complete, j, &j->work) != napi_ok)
    {
        if (j->work)
            napi_delete_async_work(env, j->work);
        if (j->owner)
            napi_delete_reference(env, j->owner);
        napi_value message, error;
        napi_create_string_utf8(env, "unable to prepare detection", NAPI_AUTO_LENGTH, &message);
        napi_create_error(env, NULL, message, &error);
        napi_reject_deferred(env, j->deferred, error);
        free(j);
        return promise;
    }
    ctx->busy = 1;
    if (napi_queue_async_work(env, j->work) != napi_ok)
    {
        ctx->busy = 0;
        napi_delete_async_work(env, j->work);
        napi_delete_reference(env, j->owner);
        napi_value message, error;
        napi_create_string_utf8(env, "unable to queue detection", NAPI_AUTO_LENGTH, &message);
        napi_create_error(env, NULL, message, &error);
        napi_reject_deferred(env, j->deferred, error);
        free(j);
        return promise;
    }
    return promise;
}
static node_context *getctx(napi_env e, napi_value v)
{
    node_context *c = context_unwrap(e, v);
    return context_native(c) ? c : NULL;
}
napi_value probe_begin(napi_env e, napi_callback_info i)
{
    napi_value a[1];
    size_t n = 1;
    args(e, i, a, &n);
    node_context *c = n ? getctx(e, a[0]) : NULL;
    if (!c)
        return context_error(e, "Context is closed");
    if (c->busy)
        return context_error(e, "Context is busy");
    return context_status(e, termage_probe_begin(c->value)) ? context_undefined(e) : NULL;
}
napi_value probe_feed(napi_env e, napi_callback_info i)
{
    napi_value a[2];
    size_t n = 2;
    args(e, i, a, &n);
    node_context *c = n > 1 ? getctx(e, a[0]) : NULL;
    if (!c)
        return context_error(e, "Context is closed");
    if (c->busy)
        return context_error(e, "Context is busy");
    void *p;
    size_t z;
    if (napi_get_buffer_info(e, a[1], &p, &z) != napi_ok)
        return context_error(e, "probe data must be a Buffer");
    return context_status(e, termage_probe_feed(c->value, p, z)) ? context_undefined(e) : NULL;
}
napi_value probe_end(napi_env e, napi_callback_info i)
{
    napi_value a[1], v;
    size_t n = 1;
    args(e, i, a, &n);
    node_context *c = n ? getctx(e, a[0]) : NULL;
    if (!c)
        return context_error(e, "Context is closed");
    if (c->busy)
        return context_error(e, "Context is busy");
    termage_protocol p;
    if (!context_status(e, termage_probe_end(c->value, &p)))
        return NULL;
    napi_create_int32(e, p, &v);
    return v;
}
napi_value probe_passthrough(napi_env e, napi_callback_info i)
{
    napi_value a[2], v;
    size_t n = 2;
    args(e, i, a, &n);
    node_context *c = n > 1 ? getctx(e, a[0]) : NULL;
    if (!c)
        return context_error(e, "Context is closed");
    if (c->busy)
        return context_error(e, "Context is busy");
    uint8_t *p;
    size_t z;
    if (napi_get_buffer_info(e, a[1], (void **)&p, &z) != napi_ok)
        return context_error(e, "probe buffer must be a Buffer");
    size_t used = 0;
    if (!context_status(e, termage_probe_read_passthrough(c->value, p, z, &used)))
        return NULL;
    napi_create_uint32(e, (uint32_t)used, &v);
    return v;
}
