/* COMPILE-CHECK STUB, NOT A QNX HEADER.  See tests/qnx_stub/README.md. */
#ifndef QNX_STUB_RESMGR_H
#define QNX_STUB_RESMGR_H

#include <stdint.h>
#include <stddef.h>
#include <sys/iofunc.h>
#include <sys/dispatch.h>

/* As on QNX, <sys/iofunc.h> must be included before <sys/resmgr.h> so that
 * RESMGR_HANDLE_T resolves to the iofunc attribute type. */
#ifndef QNX_STUB_IOFUNC_H
#error "include <sys/iofunc.h> before <sys/resmgr.h>"
#endif
#define RESMGR_HANDLE_T iofunc_attr_t

#define _RESMGR_NOREPLY (-2)
#define _RESMGR_CONNECT_NFUNCS 1
#define _RESMGR_IO_NFUNCS 1

enum _file_type {
    _FTYPE_ANY = 0
};

typedef struct _resmgr_attr {
    unsigned  flags;
    unsigned  nparts_max;
    unsigned  msg_max_size;
    unsigned  other_count;
    void     *other;
} resmgr_attr_t;

typedef struct _resmgr_connect_funcs {
    int (*open)(resmgr_context_t *ctp, void *msg, RESMGR_OCB_T *ocb);
    int stub;
} resmgr_connect_funcs_t;

typedef struct _resmgr_io_funcs {
    int (*read)(resmgr_context_t *ctp, io_read_t *msg, RESMGR_OCB_T *ocb);
    int (*write)(resmgr_context_t *ctp, io_write_t *msg, RESMGR_OCB_T *ocb);
    int stub;
} resmgr_io_funcs_t;

void iofunc_func_init(unsigned nconnect, resmgr_connect_funcs_t *connect,
                      unsigned nio, resmgr_io_funcs_t *io);
int  resmgr_attach(dispatch_t *dpp, resmgr_attr_t *attr, const char *path,
                   enum _file_type file_type, unsigned flags,
                   const resmgr_connect_funcs_t *connect_funcs,
                   const resmgr_io_funcs_t *io_funcs, RESMGR_HANDLE_T *handle);
int  resmgr_msgread(resmgr_context_t *ctp, void *msg, size_t nbytes, int offset);
int  resmgr_detach(dispatch_t *dpp, int id, unsigned flags);

#endif /* QNX_STUB_RESMGR_H */
