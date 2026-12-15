/*
 * RTLab - clock, scheduling and CPU load helpers.
 *
 * QNX specific code lives behind __QNX__ so the same file builds on a
 * development host for logic testing.  The host build is a convenience for
 * contributors and is never used for reported measurements.
 */
#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE 1   /* cpu_set_t and pthread_setaffinity_np in the host build */
#endif

#include "rtlab.h"

#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef __QNX__
#include <sys/neutrino.h>
#include <sys/syspage.h>
#endif

static uint64_t g_cycles_per_sec = 1000000000ull;

#ifndef __QNX__
uint64_t ClockCycles(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}
#endif

void rt_init_clock(void)
{
#ifdef __QNX__
    g_cycles_per_sec = (uint64_t)SYSPAGE_ENTRY(qtime)->cycles_per_sec;
#else
    /* Development shim: ClockCycles() below is nanoseconds, so one "cycle"
     * is one nanosecond.  Host numbers are labelled as host numbers. */
    g_cycles_per_sec = 1000000000ull;
#endif
    if (g_cycles_per_sec == 0)
        g_cycles_per_sec = 1000000000ull;
}

uint64_t rt_cycles_per_sec(void)
{
    return g_cycles_per_sec;
}

double rt_cycles_to_ns(uint64_t cycles)
{
    return (double)cycles * (1000000000.0 / (double)g_cycles_per_sec);
}

uint64_t rt_now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

int rt_set_realtime(int prio)
{
    struct sched_param sp;
    memset(&sp, 0, sizeof sp);
    sp.sched_priority = prio;
    int rc = pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);
    if (rc != 0) {
        errno = rc;
        return -1;
    }
    return 0;
}

int rt_pin_cpu(unsigned cpu)
{
#ifdef __QNX__
    uint64_t mask = 1ull << cpu;
    if (ThreadCtl(_NTO_TCTL_RUNMASK, (void *)(uintptr_t)mask) == -1)
        return -1;
    return 0;
#elif defined(__linux__)
    /* Development host only: same idea, so the experiments behave. */
    cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(cpu, &set);
    if (pthread_setaffinity_np(pthread_self(), sizeof set, &set) != 0)
        return -1;
    return 0;
#else
    (void)cpu;
    return 0;
#endif
}

int rt_sleep_until(uint64_t deadline_ns)
{
    for (;;) {
        uint64_t now = rt_now_ns();
        if (now >= deadline_ns)
            return 0;
        uint64_t left = deadline_ns - now;
        struct timespec ts;
        ts.tv_sec = (time_t)(left / 1000000000ull);
        ts.tv_nsec = (long)(left % 1000000000ull);
        if (nanosleep(&ts, NULL) == -1 && errno != EINTR)
            return -1;
    }
}

uint64_t rt_spin_work(uint64_t wanted_ns)
{
    uint64_t start = rt_now_ns();
    uint64_t end = start + wanted_ns;
    volatile double acc = 1.0;
    double x = 1.000001;
    while (rt_now_ns() < end) {
        /* A few floating point ops, similar in cost to a small control step */
        for (int i = 0; i < 64; i++)
            acc = acc * x + 1e-9;
    }
    if (acc == 0.0) /* keep the compiler honest */
        (void)puts("");
    return rt_now_ns() - start;
}

/* --------------------------------------------------------------- cpu load */

static volatile int g_hog_run = 0;

static void *hog_thread(void *arg)
{
    int prio = (int)(intptr_t)arg;
    if (prio > 0)
        (void)rt_set_realtime(prio);

    volatile double acc = 1.0;
    double x = 1.0000001;
    while (g_hog_run) {
        for (int i = 0; i < 4096; i++)
            acc = acc * x + 1e-12;
        if (acc < 0.0)
            acc = 1.0;
    }
    return NULL;
}

int rt_hog_start(int n, int prio)
{
    if (n <= 0)
        return 0;
    if (n > 64)
        n = 64;
    g_hog_run = 1;
    for (int i = 0; i < n; i++) {
        pthread_t t;
        pthread_attr_t a;
        pthread_attr_init(&a);
        pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
        pthread_attr_setstacksize(&a, 256 * 1024);
        int rc = pthread_create(&t, &a, hog_thread, (void *)(intptr_t)prio);
        pthread_attr_destroy(&a);
        if (rc != 0) {
            g_hog_run = 0;
            errno = rc;
            return -1;
        }
    }
    return 0;
}

void rt_hog_stop(void)
{
    g_hog_run = 0;
}
