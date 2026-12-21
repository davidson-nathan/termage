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
typedef struct node_image
{
    node_handle handle;
    termage_image *value;
} node_image;
extern void *context_unwrap(napi_env, napi_value);
extern termage_context *context_native(void *);
extern napi_value context_error(napi_env, const char *);
extern int context_status(napi_env, termage_status);

static int bytes(napi_env env, napi_value v, const uint8_t **p, size_t *n)
{
    bool is_buffer = false;
    if (napi_is_buffer(env, v, &is_buffer) == napi_ok && is_buffer)
        return napi_get_buffer_info(env, v, (void **)p, n) == napi_ok;
    bool is_typed = false;
    napi_is_typedarray(env, v, &is_typed);
    if (is_typed)
    {
        napi_typedarray_type type;
        size_t length, offset;
        void *data;
        napi_value arraybuffer;
        if (napi_get_typedarray_info(env, v, &type, &length, &data, &arraybuffer, &offset)
                != napi_ok
            || type != napi_uint8_array)
            return 0;
        *p = data;
        *n = length;
        return 1;
    }
    return 0;
}
static void image_finalize(napi_env env, void *data, void *hint)
{
    (void)env;
    (void)hint;
    node_image *img = data;
    if (img)
    {
        if (img->value)
            termage_image_destroy(img->value);
        free(img);
    }
}
void *image_unwrap(napi_env env, napi_value value)
{
    node_image *image = NULL;
    if (napi_unwrap(env, value, (void **)&image) != napi_ok
        || !node_handle_is(image, NODE_HANDLE_IMAGE) || !image->value)
        return NULL;
    return image->value;
}
napi_value image_load(napi_env env, napi_callback_info info)
{
    napi_value argv[2], result;
    size_t argc = 2;
    if (napi_get_cb_info(env, info, &argc, argv, NULL, NULL) != napi_ok || argc != 2)
        return context_error(env, "loadImage requires a Context and image bytes");
    termage_context *ctx = context_native(context_unwrap(env, argv[0]));
    if (!ctx)
        return context_error(env, "Context is closed");
    node_context *state = context_unwrap(env, argv[0]);
    if (state->busy)
        return context_error(env, "Context is busy");
    const uint8_t *data;
    size_t size;
    if (!bytes(env, argv[1], &data, &size) || size == 0)
        return context_error(env, "image input must be a non-empty Buffer or Uint8Array");
    node_image *image = calloc(1, sizeof(*image));
    if (!image)
        return context_error(env, "out of memory");
    node_handle_init(&image->handle, NODE_HANDLE_IMAGE);
    termage_status st = termage_image_load(ctx, data, size, &image->value);
    if (!context_status(env, st))
    {
        free(image);
        return NULL;
    }
    uint32_t width = 0, height = 0;
    st = termage_image_get_size(image->value, &width, &height);
    if (!context_status(env, st))
    {
        image_finalize(env, image, NULL);
        return NULL;
    }
    if (napi_create_object(env, &result) != napi_ok)
    {
        image_finalize(env, image, NULL);
        return NULL;
    }
    napi_value w, h;
    napi_create_uint32(env, width, &w);
    napi_create_uint32(env, height, &h);
    napi_set_named_property(env, result, "width", w);
    napi_set_named_property(env, result, "height", h);
    if (napi_wrap(env, result, image, image_finalize, NULL, NULL) != napi_ok)
    {
        image_finalize(env, image, NULL);
        return context_error(env, "unable to wrap Image");
    }
    return result;
}
napi_value image_destroy(napi_env env, napi_callback_info info)
{
    napi_value argv[1];
    size_t argc = 1;
    if (napi_get_cb_info(env, info, &argc, argv, NULL, NULL) != napi_ok || !argc)
        return context_error(env, "destroyImage requires an Image");
    node_image *img = NULL;
    if (napi_unwrap(env, argv[0], (void **)&img) != napi_ok
        || !node_handle_is(img, NODE_HANDLE_IMAGE))
        return context_error(env, "invalid Image");
    if (img->value)
    {
        termage_image_destroy(img->value);
        img->value = NULL;
    }
    return NULL;
}
