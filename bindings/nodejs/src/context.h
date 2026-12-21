#ifndef TERMAGE_NODE_CONTEXT_H
#define TERMAGE_NODE_CONTEXT_H

#include <node_api.h>
#include "termage.h"
#include "handle.h"

/*
 * Shared layout for the native Context wrapper. Every translation unit that
 * casts a Context user data pointer must use this definition so field offsets
 * stay identical across the addon's separate compilation units.
 */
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

#endif
