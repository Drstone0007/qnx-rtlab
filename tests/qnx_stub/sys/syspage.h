/* COMPILE-CHECK STUB, NOT A QNX HEADER.  See tests/qnx_stub/README.md. */
#ifndef QNX_STUB_SYSPAGE_H
#define QNX_STUB_SYSPAGE_H

#include <stdint.h>

struct qtime_entry {
    uint32_t cycles_per_sec;
    uint32_t nsec_per_cycle;
    uint32_t timer_rate;
    uint32_t timer_scale;
    uint32_t intr;
    uint64_t boot_time;
};

/* In a real build SYSPAGE_ENTRY(qtime) resolves into the read-only system
 * page the kernel publishes at startup. */
#define SYSPAGE_ENTRY(x) (stub_syspage_##x())

static inline const struct qtime_entry *stub_syspage_qtime(void)
{
    static const struct qtime_entry q = { 19200000u, 0, 0, 0, 0, 0 };
    return &q;
}

#endif /* QNX_STUB_SYSPAGE_H */
