/* COMPILE-CHECK STUB, NOT A QNX HEADER.  See tests/qnx_stub/README.md. */
#ifndef QNX_STUB_DISPATCH_H
#define QNX_STUB_DISPATCH_H

#include <stddef.h>

typedef struct _dispatch {
    int stub;
} dispatch_t;

typedef struct _dispatch_context {
    int stub;
} dispatch_context_t;

dispatch_t         *dispatch_create(void);
dispatch_context_t *dispatch_context_alloc(dispatch_t *dpp);
dispatch_context_t *dispatch_block(dispatch_context_t *ctp);
int                 dispatch_handler(dispatch_t *dpp, dispatch_context_t *ctp);
int                 dispatch_destroy(dispatch_t *dpp);

#endif /* QNX_STUB_DISPATCH_H */
