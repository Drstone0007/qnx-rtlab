/*
 * COMPILE-CHECK STUB, NOT A QNX HEADER.
 *
 * tests/qnx_stub/ lets a contributor with only a host compiler type-check the
 * __QNX__ code paths (the pulse loop, the resource manager) against the
 * documented QNX 8.0 signatures.  It catches typos, missing includes and
 * wrong argument counts before a real SDP build.  It cannot catch a signature
 * that QNX documents differently from what is written here, so a clean run
 * is a smoke test, not proof: the authoritative build is `make` with qcc.
 *
 * Signatures follow the QNX SDP 8.0 C Library Reference.
 */
#ifndef QNX_STUB_NEUTRINO_H
#define QNX_STUB_NEUTRINO_H

#include <stdint.h>
#include <stddef.h>
#include <signal.h>
#include <sys/types.h>

/* struct _pulse: the fields used by the receive are type, subtype, code,
 * value; layout approximate, only completeness matters here. */
struct _pulse {
    uint16_t type;
    uint16_t subtype;
    int16_t  code;
    uint16_t zero;
    uint32_t value;
    int32_t  scoid;
};

#define _NTO_SIDE_CHANNEL       0x80000000u
#define _NTO_CHF_FIXED_PRIORITY 0x00000010u
#define _NTO_TIMEOUT_RECEIVE    0x00000001u
#define _NTO_TCTL_RUNMASK       7
#define SIGEV_PULSE_PRIO_INHERIT 0x00000000

/* SIGEV_PULSE_INIT(event, coid, prio, code, value) */
#define SIGEV_PULSE_INIT(sev, coid_, prio_, code_, value_)                    \
    do {                                                                       \
        struct sigevent *_s = (sev);                                           \
        _s->sigev_notify = SIGEV_SIGNAL;                                       \
        _s->sigev_signo = (int)(code_);                                        \
        (void)(coid_); (void)(prio_); (void)(value_);                          \
    } while (0)

int      ChannelCreate(unsigned flags);
int      ChannelDestroy(int chid);
int      ConnectAttach(uint32_t nd, pid_t pid, int chid, unsigned index, int flags);
int      ConnectDetach(int coid);
int      TimerTimeout(clockid_t id, uint32_t flags, const struct sigevent *notify,
                      const uint64_t *ntime, uint64_t *otime);
int      MsgReceivePulse(int chid, void *pulse, size_t bytes, void *info);
int      MsgReply(int rcvid, int status, const void *msg, size_t nbytes);
int      MsgError(int rcvid, int err);
int      MsgSendPulse(int coid, int priority, int code, int value);
uint64_t ClockCycles(void);
int      ThreadCtl(int cmd, void *data);

#endif /* QNX_STUB_NEUTRINO_H */
