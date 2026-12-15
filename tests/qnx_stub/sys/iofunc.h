/* COMPILE-CHECK STUB, NOT A QNX HEADER.  See tests/qnx_stub/README.md. */
#ifndef QNX_STUB_IOFUNC_H
#define QNX_STUB_IOFUNC_H

#include <stdint.h>
#include <stddef.h>
#include <sys/types.h>
#include <sys/stat.h>

/* QNX defines EOK (0) in <errno.h>; glibc does not, so the stub does. */
#ifndef EOK
#define EOK 0
#endif

typedef struct _resmgr_context {
    int rcvid;
} resmgr_context_t;

typedef struct _iofunc_attr {
    uint32_t mode;
    uint32_t nbytes;
    int      stub;
} iofunc_attr_t;

typedef struct _iofunc_ocb {
    iofunc_attr_t *attr;
    off_t          offset;
    int            stub;
} iofunc_ocb_t;

/* Applications that supply their own OCB typedef it to RESMGR_OCB_T. */
#define RESMGR_OCB_T iofunc_ocb_t

typedef struct _io_read {
    struct {
        uint16_t type;
        uint16_t combine_len;
        uint32_t nbytes;
        uint32_t xtype;
        uint32_t zero;
    } i;
} io_read_t;

typedef struct _io_write {
    struct {
        uint16_t type;
        uint16_t combine_len;
        uint32_t nbytes;
        uint32_t xtype;
        uint32_t zero;
    } i;
} io_write_t;

int iofunc_attr_init(iofunc_attr_t *attr, mode_t mode, struct stat *dir,
                     void *info);
int iofunc_read_verify(resmgr_context_t *ctp, io_read_t *msg, RESMGR_OCB_T *ocb,
                       int *status);
int iofunc_write_verify(resmgr_context_t *ctp, io_write_t *msg, RESMGR_OCB_T *ocb,
                        int *status);

#endif /* QNX_STUB_IOFUNC_H */
