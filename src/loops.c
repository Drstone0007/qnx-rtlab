/*
 * RTLab - the five wait strategies.
 *
 * Every strategy waits for the same absolute deadline, so the difference
 * between them is purely how the operating system is asked to wake the
 * thread.  That is what makes the comparison fair.
 *
 *   pulse  QNX timer pulse on a channel.  The kernel wakes the thread
 *          straight into the receive, no signal delivery, no user space
 *          round trip.  This is the recommended pattern for periodic
 *          real-time work on QNX.
 *   posix  POSIX per-process timer with a signal.  Portable, but the wakeup
 *          goes through signal delivery.
 *   sleep  nanosleep() onto the absolute deadline.  Portable, no drift, but
 *          the wakeup is only as good as the sleep timer.
 *   naive  nanosleep(period) each iteration.  The classic first attempt:
 *          it accumulates the work time into every period and drifts.
 *   spin   busy wait on the clock.  The lower bound of achievable latency,
 *          at the cost of a core.  Useful as a reference line.
 */
#include "rtlab.h"

#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <string.h>
#include <time.h>

#ifdef __QNX__
#include <sys/neutrino.h>
#endif

#define RTLAB_PULSE_CODE 1

/* ------------------------------------------------------------------ pulse */
#ifdef __QNX__

static int              g_chid = -1;
static int              g_coid = -1;
static struct sigevent  g_sev;

static int pulse_init(uint64_t period_ns, int prio)
{
    (void)period_ns;
    (void)prio;
    g_chid = ChannelCreate(_NTO_CHF_FIXED_PRIORITY);
    if (g_chid == -1)
        return -1;
    g_coid = ConnectAttach(0, 0, g_chid, _NTO_SIDE_CHANNEL, 0);
    if (g_coid == -1)
        return -1;
    SIGEV_PULSE_INIT(&g_sev, g_coid, SIGEV_PULSE_PRIO_INHERIT, RTLAB_PULSE_CODE, 0);
    return 0;
}

static int pulse_wait(uint64_t deadline_ns)
{
    struct _pulse pulse;
    uint64_t when = deadline_ns;

    /* Arm the timeout first, then block.  The kernel delivers a pulse when
     * the deadline expires, which unblocks the receive. */
    if (TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE, NULL, &when, NULL) == -1)
        return -1;

    if (MsgReceivePulse(g_chid, &pulse, sizeof pulse, NULL) == -1) {
        if (errno == ETIMEDOUT)
            return 0;               /* the normal, on-time case */
        if (errno == EINTR)
            return 0;
        return -1;
    }
    return 0;                       /* an unexpected pulse, keep going */
}

static void pulse_fini(void)
{
    if (g_coid != -1) {
        ConnectDetach(g_coid);
        g_coid = -1;
    }
    if (g_chid != -1) {
        ChannelDestroy(g_chid);
        g_chid = -1;
    }
}

#else /* development host: no QNX channels, use a POSIX timer instead */

static timer_t g_sim_timer;
static sigset_t g_sim_set;

static int pulse_init(uint64_t period_ns, int prio)
{
    struct sigevent sev;
    (void)period_ns;
    (void)prio;
    memset(&sev, 0, sizeof sev);
    sev.sigev_notify = SIGEV_SIGNAL;
    sev.sigev_signo = SIGUSR1;
    sigemptyset(&g_sim_set);
    sigaddset(&g_sim_set, SIGUSR1);
    pthread_sigmask(SIG_BLOCK, &g_sim_set, NULL);
    return timer_create(CLOCK_MONOTONIC, &sev, &g_sim_timer);
}

static int pulse_wait(uint64_t deadline_ns)
{
    struct itimerspec its;
    memset(&its, 0, sizeof its);
    its.it_value.tv_sec = (time_t)(deadline_ns / 1000000000ull);
    its.it_value.tv_nsec = (long)(deadline_ns % 1000000000ull);
    if (timer_settime(g_sim_timer, TIMER_ABSTIME, &its, NULL) == -1)
        return -1;
    return (sigwaitinfo(&g_sim_set, NULL) == -1) ? -1 : 0;
}

static void pulse_fini(void)
{
    timer_delete(g_sim_timer);
}

#endif

/* ------------------------------------------------------------------ posix */

static timer_t g_timer;
static sigset_t g_set;

static int posix_init(uint64_t period_ns, int prio)
{
    struct sigevent sev;
    (void)period_ns;
    (void)prio;
    memset(&sev, 0, sizeof sev);
    sev.sigev_notify = SIGEV_SIGNAL;
    sev.sigev_signo = SIGUSR2;
    sigemptyset(&g_set);
    sigaddset(&g_set, SIGUSR2);
    pthread_sigmask(SIG_BLOCK, &g_set, NULL);
    return timer_create(CLOCK_MONOTONIC, &sev, &g_timer);
}

static int posix_wait(uint64_t deadline_ns)
{
    struct itimerspec its;
    memset(&its, 0, sizeof its);
    its.it_value.tv_sec = (time_t)(deadline_ns / 1000000000ull);
    its.it_value.tv_nsec = (long)(deadline_ns % 1000000000ull);
    if (timer_settime(g_timer, TIMER_ABSTIME, &its, NULL) == -1)
        return -1;
    return (sigwaitinfo(&g_set, NULL) == -1) ? -1 : 0;
}

static void posix_fini(void)
{
    timer_delete(g_timer);
}

/* ------------------------------------------------------------------ sleep */

static int sleep_init(uint64_t period_ns, int prio)
{
    (void)period_ns;
    (void)prio;
    return 0;
}

static int sleep_wait(uint64_t deadline_ns)
{
    return rt_sleep_until(deadline_ns);
}

static void sleep_fini(void) { }

/* ------------------------------------------------------------------ naive */

static uint64_t g_naive_period = 1000000ull;

static int naive_init(uint64_t period_ns, int prio)
{
    g_naive_period = period_ns;
    (void)prio;
    return 0;
}

static int naive_wait(uint64_t deadline_ns)
{
    (void)deadline_ns;
    struct timespec ts;
    ts.tv_sec = (time_t)(g_naive_period / 1000000000ull);
    ts.tv_nsec = (long)(g_naive_period % 1000000000ull);
    while (nanosleep(&ts, &ts) == -1) {
        if (errno != EINTR)
            return -1;
    }
    return 0;
}

static void naive_fini(void) { }

/* ------------------------------------------------------------------- spin */

static int spin_init(uint64_t period_ns, int prio)
{
    (void)period_ns;
    (void)prio;
    return 0;
}

static int spin_wait(uint64_t deadline_ns)
{
    while (rt_now_ns() < deadline_ns)
        ;
    return 0;
}

static void spin_fini(void) { }

/* ------------------------------------------------------------------ table */

static const rtloop_t g_loops[] = {
    { "pulse", "QNX timer pulse (kernel wakeup)", pulse_init, pulse_wait, pulse_fini },
    { "posix", "POSIX timer and signal",          posix_init, posix_wait, posix_fini },
    { "sleep", "Sleep onto an absolute deadline", sleep_init, sleep_wait, sleep_fini },
    { "naive", "Naive nanosleep(period)",         naive_init, naive_wait, naive_fini },
    { "spin",  "Busy wait (latency floor)",       spin_init,  spin_wait,  spin_fini  },
};

size_t rtloop_count(void)
{
    return sizeof g_loops / sizeof g_loops[0];
}

const rtloop_t *rtloop_at(size_t index)
{
    if (index >= rtloop_count())
        return NULL;
    return &g_loops[index];
}

const rtloop_t *rtloop_lookup(const char *name)
{
    for (size_t i = 0; i < rtloop_count(); i++) {
        if (strcmp(g_loops[i].name, name) == 0)
            return &g_loops[i];
    }
    return NULL;
}
