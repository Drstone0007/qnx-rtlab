/*
 * RTLab - a real-time jitter measurement lab for QNX 8.0
 *
 * Shared declarations. Everything here is deliberately plain C11 with no
 * dependencies beyond libc and libm, so the same sources build with
 * qcc (QNX target) and with a host compiler (development only).
 */
#ifndef RTLAB_H
#define RTLAB_H

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>

#define RTLAB_VERSION "1.0.0"

/* ------------------------------------------------------------------ clock */
#ifndef __QNX__
/* Development shim, never used for reported numbers: on a host build the
 * cycle counter is CLOCK_MONOTONIC in nanoseconds, which matches the
 * cycles_per_sec value that rt_init_clock() reports off QNX. */
uint64_t ClockCycles(void);
#endif

/* Initialises the cycle counter scale.  On QNX this reads the system page
 * entry that QNX maintains for the high resolution timer, on a development
 * host it falls back to CLOCK_MONOTONIC nanoseconds. */
void     rt_init_clock(void);
uint64_t rt_cycles_per_sec(void);
double   rt_cycles_to_ns(uint64_t cycles);
uint64_t rt_now_ns(void);

/* ------------------------------------------------------------------ system */
/* Puts the calling thread on SCHED_FIFO with the given priority.
 * Returns 0 on success, -1 with errno set otherwise. */
int  rt_set_realtime(int prio);

/* Pins the calling thread to one CPU.  No-op (returns 0) off QNX. */
int  rt_pin_cpu(unsigned cpu);

/* Sleeps "at least" ns onto an absolute CLOCK_MONOTONIC deadline. */
int  rt_sleep_until(uint64_t deadline_ns);

/* Burns CPU until at least wanted_ns of wall clock time has passed. */
uint64_t rt_spin_work(uint64_t wanted_ns);

/* --------------------------------------------------------------- cpu load */
/* Starts n background load threads at the given SCHED_FIFO priority.
 * They run a float kernel in a loop until rt_hog_stop() is called. */
int  rt_hog_start(int n, int prio);
void rt_hog_stop(void);

/* ------------------------------------------------------------------ loops */
/* A "wait strategy": how the benchmark thread waits for its next deadline.
 * This is the part of the design that differs between a naive program and a
 * real-time one, and it is the thing RTLab measures. */
typedef struct {
    const char *name;           /* csv name, e.g. "pulse"                  */
    const char *title;          /* human title, e.g. "QNX timer pulse"     */
    int  (*init)(uint64_t period_ns, int prio);
    int  (*wait_until)(uint64_t deadline_ns);
    void (*fini)(void);
} rtloop_t;

const rtloop_t *rtloop_lookup(const char *name);
const rtloop_t *rtloop_at(size_t index);
size_t          rtloop_count(void);

/* ------------------------------------------------------------------ stats */
typedef struct {
    int64_t *v;
    size_t   n;
    size_t   cap;
} sample_buf;

int      sb_init(sample_buf *b, size_t cap);
void     sb_free(sample_buf *b);
int      sb_push(sample_buf *b, int64_t x);
void     sb_sort(sample_buf *b);
int64_t  sb_pct(const sample_buf *b, double p);   /* sorted input */
int64_t  sb_min(const sample_buf *b);             /* sorted input */
int64_t  sb_max(const sample_buf *b);             /* sorted input */
double   sb_mean(const sample_buf *b);
double   sb_stddev(const sample_buf *b);
void     sb_json(FILE *f, const sample_buf *b);   /* sorted input */

/* Renders an ASCII histogram, for terminal use during an experiment. */
void     sb_ascii_hist(FILE *f, const sample_buf *b, int rows);

#endif /* RTLAB_H */
