#include <node_api.h>
#include <stdlib.h>
#include <string.h>
#include "termage.h"
#include "handle.h"
typedef struct node_surface node_surface;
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
struct node_surface
{
    node_handle handle;
    termage_surface *value;
    node_context *context;
    napi_env env;
    napi_ref owner;
    node_surface *next;
};
extern void *context_unwrap(napi_env, napi_value);
extern termage_context *context_native(void *);
extern napi_value context_error(napi_env, const char *);
extern int context_status(napi_env, termage_status);
extern napi_value context_undefined(napi_env);
static int u32(napi_env e, napi_value o, const char *k, uint32_t *d)
{
    napi_value v;
    napi_valuetype t;
    if (napi_get_named_property(e, o, k, &v) != napi_ok || napi_typeof(e, v, &t) != napi_ok)
        return 0;
    if (t == napi_undefined)
    {
        *d = 0;
        return 1;
    }
    return t == napi_number && napi_get_value_uint32(e, v, d) == napi_ok;
}
static int placement(napi_env e, napi_value o, termage_placement *p)
{
    memset(p, 0, sizeof(*p));
    p->preserve_aspect = 1;
    if (!u32(e, o, "cols", &p->cols) || !u32(e, o, "rows", &p->rows)
        || !u32(e, o, "offsetXPx", &p->offset_x_px) || !u32(e, o, "offsetYPx", &p->offset_y_px))
        return 0;
    napi_value v;
    bool b;
    int32_t x;
    if (napi_get_named_property(e, o, "preserveAspect", &v) == napi_ok
        && napi_get_value_bool(e, v, &b) == napi_ok)
        p->preserve_aspect = b;
    if (napi_get_named_property(e, o, "hAlign", &v) == napi_ok
        && napi_get_value_int32(e, v, &x) == napi_ok)
        p->halign = x;
    if (napi_get_named_property(e, o, "vAlign", &v) == napi_ok
        && napi_get_value_int32(e, v, &x) == napi_ok)
        p->valign = x;
    return 1;
}
static int origin(napi_env e, napi_value o, termage_origin *p)
{
    memset(p, 0, sizeof(*p));
    uint32_t x;
    bool b;
    napi_value v;
    if (!u32(e, o, "col", &x))
        return 0;
    p->col = x;
    if (!u32(e, o, "row", &x))
        return 0;
    p->row = x;
    if (napi_get_named_property(e, o, "preserveCursor", &v) == napi_ok
        && napi_get_value_bool(e, v, &b) == napi_ok)
        p->preserve_cursor = b;
    if (napi_get_named_property(e, o, "synchronizedOutput", &v) == napi_ok
        && napi_get_value_bool(e, v, &b) == napi_ok)
        p->synchronized_output = b;
    return 1;
}
static node_surface *surface_arg(napi_env e, napi_value v)
{
    node_surface *s = NULL;
    if (napi_unwrap(e, v, (void **)&s) != napi_ok)
        return NULL;
    return node_handle_is(s, NODE_HANDLE_SURFACE) && s->value ? s : NULL;
}
static void surface_finalize(napi_env e, void *data, void *hint)
{
    (void)hint;
    node_surface *s = data;
    if (!s)
        return;
    if (s->context && s->context->busy)
    {
        s->next = s->context->deferred_surfaces;
        s->context->deferred_surfaces = s;
        return;
    }
    if (s->value)
    {
        int suppressed = s->context ? s->context->suppress_callbacks : 0;
        if (s->context)
            s->context->suppress_callbacks = 1;
        termage_surface_destroy(s->value);
        if (s->context)
            s->context->suppress_callbacks = suppressed;
        if (s->context && s->context->surfaces)
            s->context->surfaces--;
    }
    if (s->owner)
        napi_delete_reference(e, s->owner);
    free(s);
}

void surface_flush_deferred(node_context *ctx)
{
    node_surface *s = ctx ? ctx->deferred_surfaces : NULL;
    if (ctx)
        ctx->deferred_surfaces = NULL;
    while (s)
    {
        node_surface *next = s->next;
        s->next = NULL;
        surface_finalize(s->env, s, NULL);
        s = next;
    }
}
napi_value surface_create(napi_env e, napi_callback_info i)
{
    napi_value a[2], o;
    size_t n = 2;
    if (napi_get_cb_info(e, i, &n, a, NULL, NULL) != napi_ok || n < 2)
        return context_error(e, "surfaceCreate requires Context and options");
    node_context *c = context_unwrap(e, a[0]);
    if (!context_native(c))
        return context_error(e, "Context is closed");
    if (c->busy)
        return context_error(e, "Context is busy");
    termage_origin org;
    termage_placement p;
    if (!origin(e, a[1], &org) || !placement(e, a[1], &p))
        return context_error(e, "invalid placement");
    node_surface *s = calloc(1, sizeof(*s));
    if (!s)
        return context_error(e, "out of memory");
    termage_surface_options policy = TERMAGE_SURFACE_OPTIONS_INIT;
    napi_value policy_value;
    napi_valuetype policy_type;
    if (napi_get_named_property(e, a[1], "policy", &policy_value) != napi_ok
        || napi_typeof(e, policy_value, &policy_type) != napi_ok)
    {
        free(s);
        return context_error(e, "invalid surface policy");
    }
    if (policy_type != napi_undefined
        && (policy_type != napi_object || !u32(e, policy_value, "flags", &policy.flags)
            || !u32(e, policy_value, "cellWidthPx", &policy.cell_width_px)
            || !u32(e, policy_value, "cellHeightPx", &policy.cell_height_px)))
    {
        free(s);
        return context_error(e, "invalid surface policy");
    }
    termage_status create_status = policy_type == napi_undefined
        ? termage_surface_create(c->value, &org, &p, &s->value)
        : termage_surface_create_ex(c->value, &org, &p, &policy, &s->value);
    if (!context_status(e, create_status))
    {
        free(s);
        return NULL;
    }
    s->context = c;
    node_handle_init(&s->handle, NODE_HANDLE_SURFACE);
    c->surfaces++;
    s->env = e;
    if (napi_create_reference(e, a[0], 1, &s->owner) != napi_ok
        || napi_create_object(e, &o) != napi_ok
        || napi_wrap(e, o, s, surface_finalize, NULL, NULL) != napi_ok)
    {
        termage_surface_destroy(s->value);
        c->surfaces--;
        if (s->owner)
            napi_delete_reference(e, s->owner);
        free(s);
        return context_error(e, "unable to wrap Surface");
    }
    return o;
}
napi_value surface_present(napi_env e, napi_callback_info i)
{
    napi_value a[7];
    size_t n = 7;
    if (napi_get_cb_info(e, i, &n, a, NULL, NULL) != napi_ok || n < 6)
        return context_error(
            e, "surfacePresent requires Surface, pixels, dimensions, stride, and format");
    node_surface *s = surface_arg(e, a[0]);
    if (!s)
        return context_error(e, "Surface is closed");
    if (s->context->busy)
        return context_error(e, "Context is busy");
    void *data;
    size_t len;
    if (napi_get_buffer_info(e, a[1], &data, &len) != napi_ok)
        return context_error(e, "pixels must be a Buffer");
    uint32_t w, h, stride;
    int32_t f;
    if (napi_get_value_uint32(e, a[2], &w) != napi_ok
        || napi_get_value_uint32(e, a[3], &h) != napi_ok
        || napi_get_value_uint32(e, a[4], &stride) != napi_ok
        || napi_get_value_int32(e, a[5], &f) != napi_ok)
        return context_error(e, "invalid frame dimensions");
    size_t bytes_per_pixel;
    switch (f)
    {
    case TERMAGE_PIXFMT_RGB24:
        bytes_per_pixel = 3;
        break;
    case TERMAGE_PIXFMT_RGBA32:
    case TERMAGE_PIXFMT_BGRA32:
        bytes_per_pixel = 4;
        break;
    default:
        return context_error(e, "unsupported surface pixel format");
    }
    if (!w || !h || !stride || w > SIZE_MAX / bytes_per_pixel
        || stride < (size_t)w * bytes_per_pixel || (size_t)stride > SIZE_MAX / h
        || (size_t)stride * h > len)
        return context_error(e, "pixel buffer is shorter than stride * height");
    termage_frame_view view = TERMAGE_FRAME_VIEW_INIT;
    view.planes[0] = data;
    view.strides[0] = stride;
    view.width = w;
    view.height = h;
    view.plane_count = 1;
    view.format = (termage_pixel_format)f;
    termage_status status;
    if (n >= 7)
    {
        uint64_t generation;
        bool lossless = false;
        if (napi_get_value_bigint_uint64(e, a[6], &generation, &lossless) != napi_ok || !lossless)
            return context_error(e, "generation must be an unsigned bigint");
        status = termage_surface_present_generation(s->value, &view, generation);
    }
    else
        status = termage_surface_present(s->value, &view);
    return context_status(e, status) ? context_undefined(e) : NULL;
}
napi_value surface_draw(napi_env e, napi_callback_info i)
{
    napi_value a[2];
    size_t n = 2;
    napi_get_cb_info(e, i, &n, a, NULL, NULL);
    node_surface *s = n ? surface_arg(e, a[0]) : NULL;
    extern void *image_unwrap(napi_env, napi_value);
    void *img = n > 1 ? image_unwrap(e, a[1]) : NULL;
    if (!s || !img)
        return context_error(e, "invalid Surface or Image");
    if (s->context->busy)
        return context_error(e, "Context is busy");
    return context_status(e, termage_surface_draw(s->value, img)) ? context_undefined(e) : NULL;
}
napi_value surface_configure(napi_env e, napi_callback_info i)
{
    napi_value a[2];
    size_t n = 2;
    napi_get_cb_info(e, i, &n, a, NULL, NULL);
    node_surface *s = n ? surface_arg(e, a[0]) : NULL;
    if (!s || n < 2)
        return context_error(e, "invalid Surface options");
    if (s->context->busy)
        return context_error(e, "Context is busy");
    termage_origin o;
    termage_placement p;
    if (!origin(e, a[1], &o) || !placement(e, a[1], &p))
        return context_error(e, "invalid placement");
    return context_status(e, termage_surface_configure(s->value, &o, &p)) ? context_undefined(e)
                                                                          : NULL;
}
napi_value surface_occlusions(napi_env e, napi_callback_info i)
{
    napi_value a[2];
    size_t n = 2;
    napi_get_cb_info(e, i, &n, a, NULL, NULL);
    node_surface *s = n ? surface_arg(e, a[0]) : NULL;
    if (!s)
        return context_error(e, "Surface is closed");
    if (s->context->busy)
        return context_error(e, "Context is busy");
    bool arr = false;
    if (n > 1)
        napi_is_array(e, a[1], &arr);
    uint32_t count = 0;
    if (arr)
        napi_get_array_length(e, a[1], &count);
    termage_rect *r = count ? calloc(count, sizeof(*r)) : NULL;
    if (count && !r)
        return context_error(e, "out of memory");
    for (uint32_t j = 0; j < count; j++)
    {
        napi_value q;
        napi_get_element(e, a[1], j, &q);
        u32(e, q, "col", &r[j].col);
        u32(e, q, "row", &r[j].row);
        u32(e, q, "cols", &r[j].cols);
        u32(e, q, "rows", &r[j].rows);
    }
    termage_status st = termage_surface_set_occlusions(s->value, r, count);
    free(r);
    return context_status(e, st) ? context_undefined(e) : NULL;
}
napi_value surface_layer(napi_env e, napi_callback_info i)
{
    napi_value a[2];
    size_t n = 2;
    napi_get_cb_info(e, i, &n, a, NULL, NULL);
    node_surface *s = n ? surface_arg(e, a[0]) : NULL;
    if (!s || n < 2)
        return context_error(e, "invalid Surface layer");
    if (s->context->busy)
        return context_error(e, "Context is busy");
    termage_layer l = {0};
    uint32_t x;
    if (u32(e, a[1], "plane", &x))
        l.plane = (termage_layer_plane)x;
    if (u32(e, a[1], "order", &x))
        l.order = x;
    return context_status(e, termage_surface_set_layer(s->value, l)) ? context_undefined(e) : NULL;
}
napi_value surface_clear(napi_env e, napi_callback_info i)
{
    napi_value a[1];
    size_t n = 1;
    napi_get_cb_info(e, i, &n, a, NULL, NULL);
    node_surface *s = n ? surface_arg(e, a[0]) : NULL;
    if (!s)
        return context_error(e, "Surface is closed");
    if (s->context->busy)
        return context_error(e, "Context is busy");
    return context_status(e, termage_surface_clear(s->value)) ? context_undefined(e) : NULL;
}
napi_value surface_stats(napi_env e, napi_callback_info i)
{
    napi_value a[1], o, v;
    size_t n = 1;
    napi_get_cb_info(e, i, &n, a, NULL, NULL);
    node_surface *s = n ? surface_arg(e, a[0]) : NULL;
    if (!s)
        return context_error(e, "Surface is closed");
    if (s->context->busy)
        return context_error(e, "Context is busy");
    termage_surface_stats st;
    if (!context_status(e, termage_surface_get_stats(s->value, &st)))
        return NULL;
    napi_create_object(e, &o);
    napi_create_double(e, (double)st.frames, &v);
    napi_set_named_property(e, o, "frames", v);
    napi_create_double(e, (double)st.bytes_written, &v);
    napi_set_named_property(e, o, "bytesWritten", v);
    napi_create_double(e, (double)st.packets, &v);
    napi_set_named_property(e, o, "packets", v);
    napi_create_double(e, (double)st.write_ns, &v);
    napi_set_named_property(e, o, "writeNs", v);
    return o;
}
napi_value surface_info(napi_env e, napi_callback_info i)
{
    napi_value a[1], o, v;
    size_t n = 1;
    napi_get_cb_info(e, i, &n, a, NULL, NULL);
    node_surface *s = n ? surface_arg(e, a[0]) : NULL;
    if (!s || s->context->busy)
        return context_error(e, "Surface is closed or context is busy");
    uint32_t caps = 0;
    uint64_t generation = 0;
    termage_rect r = {0};
    if (!context_status(e, termage_surface_get_caps(s->value, &caps))
        || !context_status(e, termage_surface_get_damage(s->value, &r))
        || !context_status(e, termage_surface_get_generation(s->value, &generation)))
        return NULL;
    napi_create_object(e, &o);
    napi_create_uint32(e, caps, &v);
    napi_set_named_property(e, o, "caps", v);
    napi_create_bigint_uint64(e, generation, &v);
    napi_set_named_property(e, o, "generation", v);
    napi_value damage;
    napi_create_object(e, &damage);
    const char *names[] = {"col", "row", "cols", "rows"};
    uint32_t values[] = {r.col, r.row, r.cols, r.rows};
    for (size_t k = 0; k < 4; k++)
    {
        napi_create_uint32(e, values[k], &v);
        napi_set_named_property(e, damage, names[k], v);
    }
    napi_set_named_property(e, o, "damage", damage);
    return o;
}

napi_value surface_ack_damage(napi_env e, napi_callback_info i)
{
    napi_value a[1];
    size_t n = 1;
    napi_get_cb_info(e, i, &n, a, NULL, NULL);
    node_surface *s = n ? surface_arg(e, a[0]) : NULL;
    if (!s || s->context->busy)
        return context_error(e, "Surface is closed or context is busy");
    return context_status(e, termage_surface_ack_damage(s->value)) ? context_undefined(e) : NULL;
}

napi_value surface_cell_size(napi_env e, napi_callback_info i)
{
    napi_value a[3];
    size_t n = 3;
    napi_get_cb_info(e, i, &n, a, NULL, NULL);
    node_surface *s = n ? surface_arg(e, a[0]) : NULL;
    uint32_t w, h;
    if (!s || s->context->busy || n < 3 || napi_get_value_uint32(e, a[1], &w) != napi_ok
        || napi_get_value_uint32(e, a[2], &h) != napi_ok)
        return context_error(e, "invalid Surface or cell size");
    return context_status(e, termage_surface_set_cell_size(s->value, w, h)) ? context_undefined(e) : NULL;
}

napi_value surface_destroy(napi_env e, napi_callback_info i)
{
    napi_value a[1];
    size_t n = 1;
    napi_get_cb_info(e, i, &n, a, NULL, NULL);
    node_surface *s = n ? surface_arg(e, a[0]) : NULL;
    if (!s)
        return context_undefined(e);
    if (s->context->busy)
        return context_error(e, "Context is busy");
    termage_status st = termage_surface_destroy(s->value);
    s->value = NULL;
    if (s->context->surfaces)
        s->context->surfaces--;
    if (s->owner)
    {
        napi_delete_reference(e, s->owner);
        s->owner = NULL;
    }
    s->context = NULL;
    return context_status(e, st) ? context_undefined(e) : NULL;
}
