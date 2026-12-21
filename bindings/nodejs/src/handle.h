#ifndef TERMAGE_NODE_HANDLE_H
#define TERMAGE_NODE_HANDLE_H

typedef enum
{
    NODE_HANDLE_CONTEXT = 1,
    NODE_HANDLE_IMAGE,
    NODE_HANDLE_SURFACE,
    NODE_HANDLE_ANIMATION
} node_handle_kind;

typedef struct
{
    node_handle_kind kind;
} node_handle;

static inline void node_handle_init(node_handle *handle, node_handle_kind kind)
{
    handle->kind = kind;
}

static inline int node_handle_is(const void *handle, node_handle_kind kind)
{
    return handle && ((const node_handle *)handle)->kind == kind;
}

#endif
