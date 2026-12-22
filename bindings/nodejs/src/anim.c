#include <node_api.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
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
typedef struct node_animation
{
    node_handle handle;
    termage_animation *value;
    void *source;
    node_context *context;
    napi_ref owner;
    struct node_animation *next;
} node_animation;
typedef struct node_frame_ref
{
    napi_env env;
    napi_ref buffer;
} node_frame_ref;
typedef struct node_frame_source
{
    napi_env env;
    napi_ref callbacks;
    int closed;
} node_frame_source;
extern void *context_unwrap(napi_env, napi_value);
extern termage_context *context_native(void *);
extern napi_value context_error(napi_env, const char *);
extern int context_status(napi_env, termage_status);
extern napi_value context_undefined(napi_env);
extern void context_animation_release(node_context *);
static int bytes(napi_env, napi_value, const uint8_t **, size_t *);

static napi_value fail(napi_env e, const char *s)
{
    return context_error(e, s);
}
static int uint32_arg(napi_env e, napi_value v, uint32_t *out)
{
    double d;
    if (napi_get_value_double(e, v, &d) != napi_ok || d < 0 || d > UINT32_MAX || d != (uint32_t)d)
        return 0;
    *out = (uint32_t)d;
    return 1;
}
static int uint64_arg(napi_env e, napi_value v, uint64_t *out)
{
    napi_valuetype t;
    bool lossless = false;
    if (napi_typeof(e, v, &t) != napi_ok)
        return 0;
    if (t == napi_bigint)
        return napi_get_value_bigint_uint64(e, v, out, &lossless) == napi_ok && lossless;
    double d;
    if (t != napi_number || napi_get_value_double(e, v, &d) != napi_ok || d < 0
        || d > 9007199254740991.0 || d != (double)(uint64_t)d)
        return 0;
    *out = (uint64_t)d;
    return 1;
}
static napi_value uint64_value(napi_env e, uint64_t n)
{
    napi_value v;
    if (n <= 9007199254740991ULL)
        napi_create_double(e, (double)n, &v);
    else
        napi_create_bigint_uint64(e, n, &v);
    return v;
}
static void release_frame(void *userdata)
{
    node_frame_ref *ref = userdata;
    if (ref)
    {
        napi_delete_reference(ref->env, ref->buffer);
        free(ref);
    }
}
static napi_value source_method(napi_env e, node_frame_source *source, const char *name)
{
    napi_value callbacks, method;
    napi_valuetype type;
    if (!source || source->closed || !source->callbacks
        || napi_get_reference_value(e, source->callbacks, &callbacks) != napi_ok
        || napi_get_named_property(e, callbacks, name, &method) != napi_ok
        || napi_typeof(e, method, &type) != napi_ok || type != napi_function)
        return NULL;
    return method;
}
static napi_value source_receiver(napi_env e, node_frame_source *source)
{
    napi_value receiver;
    return napi_get_reference_value(e, source->callbacks, &receiver) == napi_ok ? receiver : NULL;
}
static int source_next(void *userdata, termage_frame_ref *out)
{
    node_frame_source *source = userdata;
    napi_env e = source->env;
    napi_value method = source_method(e, source, "nextFrame"), result, buffer, field;
    napi_value receiver = source_receiver(e, source);
    if (!method || !receiver
        || napi_call_function(e, receiver, method, 0, NULL, &result) != napi_ok)
        return -1;
    napi_valuetype type;
    if (napi_typeof(e, result, &type) != napi_ok)
        return -1;
    if (type == napi_undefined || type == napi_null)
        return 0;
    const uint8_t *data;
    size_t length;
    uint32_t width, height, stride;
    if (napi_get_named_property(e, result, "pixels", &buffer) != napi_ok
        || !bytes(e, buffer, &data, &length)
        || napi_get_named_property(e, result, "width", &field) != napi_ok
        || !uint32_arg(e, field, &width)
        || napi_get_named_property(e, result, "height", &field) != napi_ok
        || !uint32_arg(e, field, &height)
        || napi_get_named_property(e, result, "stride", &field) != napi_ok
        || !uint32_arg(e, field, &stride) || !width || !height || width > stride / 4U
        || (size_t)stride > SIZE_MAX / height
        || (size_t)stride * height > length)
        return -1;
    node_frame_ref *hold = calloc(1, sizeof(*hold));
    if (!hold || napi_create_reference(e, buffer, 1, &hold->buffer) != napi_ok)
    {
        free(hold);
        return -1;
    }
    hold->env = e;
    *out = (termage_frame_ref)TERMAGE_FRAME_REF_INIT;
    out->view.pts_ns = TERMAGE_FRAME_PTS_UNKNOWN;
    out->view.planes[0] = data;
    out->view.strides[0] = stride;
    out->view.width = width;
    out->view.height = height;
    out->view.struct_size = sizeof(out->view);
    out->view.version = TERMAGE_FRAME_VIEW_VERSION;
    out->view.plane_count = 1;
    out->view.format = TERMAGE_PIXFMT_RGBA32;
    napi_valuetype metadata_type;
    if (napi_get_named_property(e, result, "ptsNs", &field) == napi_ok
        && napi_typeof(e, field, &metadata_type) == napi_ok && metadata_type != napi_undefined
        && !uint64_arg(e, field, &out->view.pts_ns))
    {
        release_frame(hold);
        return -1;
    }
    if (napi_get_named_property(e, result, "durationNs", &field) == napi_ok
        && napi_typeof(e, field, &metadata_type) == napi_ok && metadata_type != napi_undefined
        && !uint64_arg(e, field, &out->view.duration_ns))
    {
        release_frame(hold);
        return -1;
    }
    out->release = release_frame;
    out->release_userdata = hold;
    return 1;
}
static int source_seek(void *userdata, uint64_t pts)
{
    node_frame_source *source = userdata;
    if (source->closed)
        return 0;
    napi_value method = source_method(source->env, source, "seek");
    if (!method)
        return 0;
    napi_value arg = uint64_value(source->env, pts), result;
    napi_value receiver = source_receiver(source->env, source);
    bool accepted = false;
    if (!receiver || napi_call_function(source->env, receiver, method, 1, &arg, &result) != napi_ok
        || napi_get_value_bool(source->env, result, &accepted) != napi_ok)
        return 0;
    return accepted ? 1 : 0;
}
static void source_close(void *userdata)
{
    node_frame_source *source = userdata;
    if (!source)
        return;
    if (!source->closed)
    {
        napi_value method = source_method(source->env, source, "close");
        napi_value receiver = source_receiver(source->env, source);
        source->closed = 1;
        if (method && receiver)
            napi_call_function(source->env, receiver, method, 0, NULL, NULL);
    }
    if (source->callbacks)
    {
        napi_delete_reference(source->env, source->callbacks);
        source->callbacks = NULL;
    }
}
static void source_cancel(void *userdata)
{
    node_frame_source *source = userdata;
    if (source->closed)
        return;
    napi_value method = source_method(source->env, source, "cancel");
    napi_value receiver = source_receiver(source->env, source);
    if (method && receiver)
        napi_call_function(source->env, receiver, method, 0, NULL, NULL);
}
static node_animation *get_anim(napi_env e, napi_value v)
{
    node_animation *a = NULL;
    if (napi_unwrap(e, v, (void **)&a) != napi_ok || !node_handle_is(a, NODE_HANDLE_ANIMATION)
        || !a->value)
        return NULL;
    return a;
}
static void finalize(napi_env e, void *p, void *h)
{
    (void)h;
    node_animation *a = p;
    if (a && a->context && a->context->busy)
    {
        if (a->source)
            ((node_frame_source *)a->source)->closed = 1;
        a->next = a->context->deferred_animations;
        a->context->deferred_animations = a;
        return;
    }
    if (a)
    {
        if (a->source)
            ((node_frame_source *)a->source)->closed = 1;
        if (a->value)
        {
            int suppressed = a->context ? a->context->suppress_callbacks : 0;
            if (a->context)
                a->context->suppress_callbacks = 1;
            termage_animation_destroy(a->value);
            if (a->context)
            {
                a->context->suppress_callbacks = suppressed;
                context_animation_release(a->context);
            }
        }
        free(a->source);
        if (a->owner)
            napi_delete_reference(e, a->owner);
        free(a);
    }
}

void animation_flush_deferred(node_context *ctx)
{
    node_animation *a = ctx ? ctx->deferred_animations : NULL;
    if (ctx)
        ctx->deferred_animations = NULL;
    while (a)
    {
        node_animation *next = a->next;
        a->next = NULL;
        finalize(ctx->env, a, NULL);
        a = next;
    }
}
static napi_value wrap_anim(napi_env e, termage_animation *a, node_context *ctx, napi_value owner)
{
    napi_value o;
    node_animation *n = calloc(1, sizeof(*n));
    if (!n)
    {
        termage_animation_destroy(a);
        return fail(e, "out of memory");
    }
    n->value = a;
    node_handle_init(&n->handle, NODE_HANDLE_ANIMATION);
    n->context = ctx;
    if (napi_create_reference(e, owner, 1, &n->owner) != napi_ok)
    {
        free(n);
        termage_animation_destroy(a);
        return fail(e, "unable to retain Context");
    }
    ctx->animations++;
    if (napi_create_object(e, &o) != napi_ok || napi_wrap(e, o, n, finalize, NULL, NULL) != napi_ok)
    {
        finalize(e, n, NULL);
        return fail(e, "unable to wrap Animation");
    }
    return o;
}
static int bytes(napi_env e, napi_value v, const uint8_t **p, size_t *z)
{
    bool b = false, t = false;
    if (napi_is_buffer(e, v, &b) == napi_ok && b)
        return napi_get_buffer_info(e, v, (void **)p, z) == napi_ok;
    if (napi_is_typedarray(e, v, &t) == napi_ok && t)
    {
        napi_typedarray_type ty;
        size_t len, off;
        void *data;
        napi_value ab;
        if (napi_get_typedarray_info(e, v, &ty, &len, &data, &ab, &off) != napi_ok
            || ty != napi_uint8_array)
            return 0;
        *p = data;
        *z = len;
        return 1;
    }
    return 0;
}
static napi_value create(napi_env e, napi_callback_info i)
{
    napi_value a[2];
    size_t n = 2;
    if (napi_get_cb_info(e, i, &n, a, NULL, NULL) != napi_ok || n < 1)
        return fail(e, "Animation.create requires a Context");
    node_context *nc = context_unwrap(e, a[0]);
    termage_context *c = context_native(nc);
    if (!c)
        return fail(e, "Context is closed");
    if (nc->busy)
        return fail(e, "Context is busy");
    termage_animation *v = NULL;
    if (!context_status(e, termage_animation_create(c, &v)))
        return NULL;
    return wrap_anim(e, v, nc, a[0]);
}
static napi_value load(napi_env e, napi_callback_info i, int webp)
{
    napi_value a[2];
    size_t n = 2;
    const uint8_t *p;
    size_t z;
    if (napi_get_cb_info(e, i, &n, a, NULL, NULL) != napi_ok || n < 2)
        return fail(e, "Animation.load requires Context and bytes");
    node_context *nc = context_unwrap(e, a[0]);
    termage_context *c = context_native(nc);
    if (!c)
        return fail(e, "Context is closed");
    if (nc->busy)
        return fail(e, "Context is busy");
    if (!bytes(e, a[1], &p, &z) || !z)
        return fail(e, "animation input must be non-empty Buffer or Uint8Array");
    termage_animation *v = NULL;
    termage_status s =
        webp ? termage_animation_load_webp(c, p, z, &v) : termage_animation_load_gif(c, p, z, &v);
    if (!context_status(e, s))
        return NULL;
    return wrap_anim(e, v, nc, a[0]);
}
static napi_value load_gif(napi_env e, napi_callback_info i)
{
    return load(e, i, 0);
}
static napi_value load_webp(napi_env e, napi_callback_info i)
{
    return load(e, i, 1);
}
static napi_value destroy(napi_env e, napi_callback_info i)
{
    napi_value a[1];
    size_t n = 1;
    napi_get_cb_info(e, i, &n, a, NULL, NULL);
    node_animation *v = n ? get_anim(e, a[0]) : NULL;
    if (v)
    {
        if (v->context && v->context->busy)
            return fail(e, "Context is busy");
        termage_animation_destroy(v->value);
        v->value = NULL;
        free(v->source);
        v->source = NULL;
        context_animation_release(v->context);
        v->context = NULL;
        if (v->owner)
        {
            napi_delete_reference(e, v->owner);
            v->owner = NULL;
        }
    }
    return context_undefined(e);
}
static napi_value info(napi_env e, napi_callback_info i, int kind)
{
    napi_value a[2], o = NULL;
    size_t n = 2;
    napi_get_cb_info(e, i, &n, a, NULL, NULL);
    node_animation *v = n ? get_anim(e, a[0]) : NULL;
    if (!v)
        return fail(e, "Animation is closed");
    if (!v->context || v->context->closed)
        return fail(e, "Context is closed");
    if (v->context->busy)
        return fail(e, "Context is busy");
    uint32_t x = 0, y = 0;
    termage_status s;
    if (kind == 0)
    {
        s = termage_animation_get_frame_count(v->value, &x);
        if (!context_status(e, s))
            return NULL;
        napi_create_uint32(e, x, &o);
        return o;
    }
    if (kind == 1)
    {
        s = termage_animation_get_size(v->value, &x, &y);
        if (!context_status(e, s))
            return NULL;
        napi_create_object(e, &o);
        napi_value q;
        napi_create_uint32(e, x, &q);
        napi_set_named_property(e, o, "width", q);
        napi_create_uint32(e, y, &q);
        napi_set_named_property(e, o, "height", q);
        return o;
    }
    if (n < 2 || !uint32_arg(e, a[1], &x))
        return fail(e, "frame index must be an unsigned 32-bit integer");
    if (kind == 2)
    {
        s = termage_animation_get_frame_delay(v->value, x, &y);
        if (!context_status(e, s))
            return NULL;
        napi_create_uint32(e, y, &o);
        return o;
    }
    const uint8_t *p = NULL;
    uint32_t stride = 0;
    s = termage_animation_get_frame_pixels(v->value, x, &p, &stride);
    if (!context_status(e, s))
        return NULL;
    if (!context_status(e, termage_animation_get_size(v->value, &x, &y)))
        return NULL;
    size_t length = (size_t)stride * y;
    napi_value result, buf, w, h, st;
    if (napi_create_buffer_copy(e, length, p, NULL, &buf) != napi_ok
        || napi_create_object(e, &result) != napi_ok)
        return NULL;
    napi_set_named_property(e, result, "pixels", buf);
    napi_create_uint32(e, x, &w);
    napi_set_named_property(e, result, "width", w);
    napi_create_uint32(e, y, &h);
    napi_set_named_property(e, result, "height", h);
    napi_create_uint32(e, stride, &st);
    napi_set_named_property(e, result, "stride", st);
    return result;
}
#define INFO_FN(name, k)                                                                           \
    static napi_value name(napi_env e, napi_callback_info i)                                       \
    {                                                                                              \
        return info(e, i, k);                                                                      \
    }
INFO_FN(frame_count, 0)
INFO_FN(size, 1)
INFO_FN(frame_delay, 2)
INFO_FN(frame_pixels, 3) static napi_value action(napi_env e, napi_callback_info i, int kind)
{
    napi_value a[4];
    size_t n = 4;
    napi_get_cb_info(e, i, &n, a, NULL, NULL);
    node_animation *v = n ? get_anim(e, a[0]) : NULL;
    if (!v)
        return fail(e, "Animation is closed");
    if (!v->context || v->context->closed)
        return fail(e, "Context is closed");
    if (v->context->busy)
        return fail(e, "Context is busy");
    termage_status s = TERMAGE_STATUS_INVALID_ARGUMENT;
    uint64_t t = 0, due = 0;
    uint32_t x = 0;
    if (kind == 0 || kind == 1)
    {
        if (n <= 1 || !uint64_arg(e, a[1], &t))
            return fail(e, "timestamp must be a non-negative safe integer or uint64 bigint");
        if (kind == 0)
        {
            termage_placement p = {0};
            p.preserve_aspect = 1;
            napi_valuetype placement_type = napi_undefined;
            if (n > 2 && napi_typeof(e, a[2], &placement_type) != napi_ok)
                return fail(e, "invalid placement");
            if (n > 2 && placement_type != napi_undefined && placement_type != napi_null)
            {
                napi_value q;
                bool b;
                if (napi_get_named_property(e, a[2], "cols", &q) == napi_ok
                    && napi_typeof(e, q, &(napi_valuetype){0}) == napi_ok
                    && !uint32_arg(e, q, &p.cols))
                    return fail(e, "placement cols must be uint32");
                if (napi_get_named_property(e, a[2], "rows", &q) == napi_ok
                    && !uint32_arg(e, q, &p.rows))
                    return fail(e, "placement rows must be uint32");
                if (napi_get_named_property(e, a[2], "preserveAspect", &q) == napi_ok
                    && napi_get_value_bool(e, q, &b) == napi_ok)
                    p.preserve_aspect = b;
            }
            s = termage_animation_play(
                v->value,
                n > 2 && placement_type != napi_undefined && placement_type != napi_null ? &p
                                                                                         : NULL,
                t, &due);
        }
        else
            s = termage_animation_tick(v->value, t, &due);
        if (!context_status(e, s))
            return NULL;
        return uint64_value(e, due);
    }
    if (kind == 2)
    {
        s = termage_animation_stop(v->value);
    }
    else if (kind == 3)
    {
        if (n < 2 || !uint32_arg(e, a[1], &x))
            return fail(e, "loop count must be uint32");
        s = termage_animation_set_loop(v->value, x);
    }
    else if (kind == 4)
    {
        s = termage_animation_end_stream(v->value);
    }
    if (!context_status(e, s))
        return NULL;
    return context_undefined(e);
}
#define ACTION_FN(name, k)                                                                         \
    static napi_value name(napi_env e, napi_callback_info i)                                       \
    {                                                                                              \
        return action(e, i, k);                                                                    \
    }
ACTION_FN(play, 0)
ACTION_FN(tick, 1)
ACTION_FN(stop, 2)
ACTION_FN(loop, 3)
ACTION_FN(end_stream, 4) static napi_value push(napi_env e, napi_callback_info i, int mode)
{
    napi_value a[7];
    size_t n = 7;
    napi_get_cb_info(e, i, &n, a, NULL, NULL);
    node_animation *v = n ? get_anim(e, a[0]) : NULL;
    if (!v)
        return fail(e, "Animation is closed");
    if (!v->context || v->context->closed)
        return fail(e, "Context is closed");
    if (v->context->busy)
        return fail(e, "Context is busy");
    const uint8_t *p;
    size_t z;
    uint32_t w, h, stride, delay = 0;
    uint64_t pts = 0, dur = 0;
    if (n < 6 || !bytes(e, a[1], &p, &z) || !uint32_arg(e, a[2], &w) || !uint32_arg(e, a[3], &h)
        || !uint32_arg(e, a[4], &stride))
        return fail(e, "invalid animation frame");
    if (!w || !h || !stride || w > stride / 4U
        || (size_t)stride > SIZE_MAX / h || (size_t)stride * h > z)
        return fail(e, "pixel buffer is shorter than stride * height");
    if (mode == 1)
    {
        if (!uint32_arg(e, a[5], &delay))
            return fail(e, "delay must be uint32");
        return context_status(e, termage_animation_feed_frame(v->value, p, w, h, stride, delay))
                   ? context_undefined(e)
                   : NULL;
    }
    if (n > 5 && !uint64_arg(e, a[5], &pts))
        return fail(e, "PTS must be uint64");
    if (n > 6 && !uint64_arg(e, a[6], &dur))
        return fail(e, "duration must be uint64");
    termage_frame_view view = TERMAGE_FRAME_VIEW_INIT;
    view.planes[0] = p;
    view.strides[0] = stride;
    view.width = w;
    view.height = h;
    view.plane_count = 1;
    view.format = TERMAGE_PIXFMT_RGBA32;
    view.pts_ns = pts;
    view.duration_ns = dur;
    if (mode == 2)
        return context_status(e, termage_animation_push_frame_copy(v->value, &view, pts, dur))
                   ? context_undefined(e)
                   : NULL;
    node_frame_ref *hold = calloc(1, sizeof(*hold));
    if (!hold || napi_create_reference(e, a[1], 1, &hold->buffer) != napi_ok)
    {
        free(hold);
        return fail(e, "unable to retain animation frame buffer");
    }
    hold->env = e;
    termage_frame_ref ref = TERMAGE_FRAME_REF_INIT;
    ref.view = view;
    ref.release = release_frame;
    ref.release_userdata = hold;
    return context_status(e, termage_animation_push_frame_ref(v->value, &ref))
               ? context_undefined(e)
               : NULL;
}
static napi_value feed(napi_env e, napi_callback_info i)
{
    return push(e, i, 1);
}
static napi_value push_copy(napi_env e, napi_callback_info i)
{
    return push(e, i, 2);
}
static napi_value push_ref(napi_env e, napi_callback_info i)
{
    return push(e, i, 0);
}
static napi_value options(napi_env e, napi_callback_info i)
{
    napi_value a[2], q;
    size_t n = 2;
    napi_get_cb_info(e, i, &n, a, NULL, NULL);
    node_animation *v = n ? get_anim(e, a[0]) : NULL;
    if (!v)
        return fail(e, "Animation is closed");
    if (!v->context || v->context->closed)
        return fail(e, "Context is closed");
    if (v->context->busy)
        return fail(e, "Context is busy");
    termage_animation_options o = TERMAGE_ANIMATION_OPTIONS_INIT;
    if (n > 1)
    {
        uint32_t *fields[] = {&o.queue_depth, &o.working_set_bytes, &o.prepared_queue_depth};
        const char *names[] = {"queueDepth", "workingSetBytes", "preparedQueueDepth"};
        for (int j = 0; j < 3; j++)
        {
            if (napi_get_named_property(e, a[1], names[j], &q) != napi_ok)
                return fail(e, "unable to read animation option");
            napi_valuetype type;
            if (napi_typeof(e, q, &type) != napi_ok)
                return fail(e, "unable to read animation option");
            if (type != napi_undefined && !uint32_arg(e, q, fields[j]))
                return fail(e, "animation options must be uint32");
        }
        int32_t drop;
        if (napi_get_named_property(e, a[1], "dropPolicy", &q) == napi_ok
            && napi_get_value_int32(e, q, &drop) == napi_ok)
            o.drop_policy = (termage_animation_drop_policy)drop;
        if (napi_get_named_property(e, a[1], "maxLatenessNs", &q) == napi_ok)
        {
            napi_valuetype type;
            if (napi_typeof(e, q, &type) != napi_ok)
                return fail(e, "unable to read animation option");
            if (type != napi_undefined && !uint64_arg(e, q, &o.max_lateness_ns))
                return fail(e, "maxLatenessNs must be uint64");
        }
    }
    return context_status(e, termage_animation_set_options(v->value, &o)) ? context_undefined(e)
                                                                          : NULL;
}
static napi_value set_source(napi_env e, napi_callback_info i)
{
    napi_value a[2];
    size_t n = 2;
    napi_get_cb_info(e, i, &n, a, NULL, NULL);
    node_animation *animation = n ? get_anim(e, a[0]) : NULL;
    napi_value method;
    napi_valuetype type;
    if (!animation || n < 2 || napi_get_named_property(e, a[1], "nextFrame", &method) != napi_ok
        || napi_typeof(e, method, &type) != napi_ok || type != napi_function)
        return fail(e, "Animation.setSource requires a nextFrame function");
    if (!animation->context || animation->context->closed)
        return fail(e, "Context is closed");
    if (animation->context->busy)
        return fail(e, "Context is busy");
    node_frame_source *source = calloc(1, sizeof(*source));
    if (!source || napi_create_reference(e, a[1], 1, &source->callbacks) != napi_ok)
    {
        free(source);
        return fail(e, "unable to retain animation source");
    }
    source->env = e;
    termage_frame_source_ops ops = {
        .struct_size = (uint32_t)sizeof(ops), .version = TERMAGE_FRAME_SOURCE_OPS_VERSION};
    ops.next_frame = source_next;
    ops.seek = source_seek;
    ops.close = source_close;
    ops.cancel = source_cancel;
    termage_status status = termage_animation_set_source(animation->value, &ops, source);
    if (!context_status(e, status))
    {
        napi_delete_reference(e, source->callbacks);
        free(source);
        return NULL;
    }
    free(animation->source);
    animation->source = source;
    return context_undefined(e);
}
#define DECL(name, fn) {name, NULL, fn, NULL, NULL, NULL, napi_default, NULL}
napi_value animation_init(napi_env e, napi_value exports)
{
    napi_property_descriptor p[] = {DECL("animationCreate", create),
                                    DECL("animationLoadGif", load_gif),
                                    DECL("animationLoadWebp", load_webp),
                                    DECL("animationDestroy", destroy),
                                    DECL("animationFrameCount", frame_count),
                                    DECL("animationSize", size),
                                    DECL("animationFrameDelay", frame_delay),
                                    DECL("animationFramePixels", frame_pixels),
                                    DECL("animationPlay", play),
                                    DECL("animationTick", tick),
                                    DECL("animationStop", stop),
                                    DECL("animationSetLoop", loop),
                                    DECL("animationFeedFrame", feed),
                                    DECL("animationPushFrameCopy", push_copy),
                                    DECL("animationPushFrameRef", push_ref),
                                    DECL("animationSetSource", set_source),
                                    DECL("animationEndStream", end_stream),
                                    DECL("animationSetOptions", options)};
    return napi_define_properties(e, exports, sizeof(p) / sizeof(p[0]), p) == napi_ok ? exports
                                                                                      : NULL;
}
