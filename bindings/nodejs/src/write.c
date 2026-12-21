#include <node_api.h>
#include <stddef.h>
#include "termage.h"
#include "context.h"

int termage_write_callback(void *user_data, const void *data, size_t size)
{
    node_context *ctx = user_data;
    if (!ctx || ctx->closed || ctx->suppress_callbacks || !ctx->writer)
        return -1;

    napi_handle_scope scope;
    if (napi_open_handle_scope(ctx->env, &scope) != napi_ok)
        return -1;

    napi_value callback, global, buffer, result;
    napi_status status = napi_get_reference_value(ctx->env, ctx->writer, &callback);
    if (status == napi_ok)
        status = napi_get_global(ctx->env, &global);
    if (status == napi_ok)
        status = napi_create_buffer_copy(ctx->env, size, data, NULL, &buffer);
    if (status == napi_ok)
    {
        napi_value arguments[] = {buffer};
        status = napi_call_function(ctx->env, global, callback, 1, arguments, &result);
    }

    bool pending = false;
    if (napi_is_exception_pending(ctx->env, &pending) == napi_ok && pending)
    {
        napi_value exception;
        napi_get_and_clear_last_exception(ctx->env, &exception);
        status = napi_pending_exception;
    }
    napi_close_handle_scope(ctx->env, scope);
    return status == napi_ok ? 0 : -1;
}
