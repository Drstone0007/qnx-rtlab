/*
 * rtlab_rm - the same measurement loop, wrapped in a QNX resource manager.
 *
 * A benchmark is a program you run.  A service is something the rest of the
 * system can use.  This file turns the measurement loop into a real QNX
 * resource manager so that any process on the box can do:
 *
 *   cat /dev/rtlab                  -> live jitter statistics
 *   echo start > /dev/rtlab         -> arm the control loop
 *   echo stop > /dev/rtlab          -> park it
 *   echo rate_us=2000 > /dev/rtlab  -> change the period
 *
 * That is the QNX pattern a robotics or medical team actually ships: a
 * named path in the namespace, a dispatch loop, and a control thread that
 * never has to leave real time to answer a client.
 *
 * QNX only.  The dispatch and iofunc frameworks have no meaning elsewhere.
 */
#include "rtlab.h"

#ifdef __QNX__

#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <sys/dispatch.h>
#include <sys/iofunc.h>
#include <sys/neutrino.h>
#include <sys/resmgr.h>

#define PRIO_CONTROL 62
#define RING_SIZE    4096

typedef struct {
    iofunc_attr_t   attr;
    pthread_mutex_t lock;

    uint64_t        period_ns;
    int             running;      /* set by write(), read by the loop      */
    int             quit;

    int64_t         ring[RING_SIZE];
    unsigned        head;
    unsigned        count;

    long            total;
    long            overruns;
    unsigned long   dropped;      /* samples skipped rather than block the loop */
    uint64_t        last_lateness_ns;
    uint64_t        started_ns;
} rtlab_dev_t;

static rtlab_dev_t g_dev;

/* The control thread must never wait for a client, so it does not lock: if a
 * reader happens to hold the lock, this sample is dropped and counted. A
 * dropped sample costs one data point. A blocked control thread would cost a
 * missed deadline, which is the whole thing this project is about. */
static void ring_push(rtlab_dev_t *d, int64_t v)
{
    if (pthread_mutex_trylock(&d->lock) != 0) {
        d->dropped++;
        return;
    }
    d->ring[d->head] = v;
    d->head = (d->head + 1) % RING_SIZE;
    if (d->count < RING_SIZE)
        d->count++;
    pthread_mutex_unlock(&d->lock);
}

static int cmp_i64(const void *a, const void *b)
{
    int64_t x = *(const int64_t *)a, y = *(const int64_t *)b;
    return (x > y) - (x < y);
}

/* Builds the text that a read() on /dev/rtlab returns. */
static int render_stats(rtlab_dev_t *d, char *buf, size_t len)
{
    int64_t snap[RING_SIZE];
    unsigned n;
    long total, overruns;
    unsigned long dropped;
    uint64_t period;

    pthread_mutex_lock(&d->lock);
    n = d->count;
    memcpy(snap, d->ring, (size_t)n * sizeof(int64_t));
    total = d->total;
    overruns = d->overruns;
    period = d->period_ns;
    dropped = d->dropped;
    pthread_mutex_unlock(&d->lock);

    if (n > 1)
        qsort(snap, n, sizeof(int64_t), cmp_i64);

    double p50 = 0, p99 = 0, pmax = 0, mean = 0;
    if (n) {
        p50 = (double)snap[(size_t)(0.50 * (double)(n - 1))];
        p99 = (double)snap[(size_t)(0.99 * (double)(n - 1))];
        pmax = (double)snap[n - 1];
        double s = 0;
        for (unsigned i = 0; i < n; i++)
            s += (double)snap[i];
        mean = s / (double)n;
    }

    return snprintf(buf, len,
                    "device:   /dev/rtlab\n"
                    "state:    %s\n"
                    "period:   %llu ns\n"
                    "samples:  %ld total, %u in window, %lu dropped\n"
                    "overruns: %ld\n"
                    "lateness: p50 %.2f us, p99 %.2f us, max %.2f us, mean %.2f us\n",
                    d->running ? "running" : "stopped",
                    (unsigned long long)period, total, n, dropped, overruns, p50 / 1000.0,
                    p99 / 1000.0, pmax / 1000.0, mean / 1000.0);
}

/* ------------------------------------------------------------ the control
 * loop itself: identical strategy to rtlab's pulse mode, kept in its own
 * thread so that answering a client never disturbs the period. */
static void *control_thread(void *arg)
{
    rtlab_dev_t *d = (rtlab_dev_t *)arg;
    const rtloop_t *lp = rtloop_lookup("pulse");

    (void)rt_set_realtime(PRIO_CONTROL);

    if (!lp || lp->init(d->period_ns, PRIO_CONTROL) == -1) {
        fprintf(stderr, "rtlab_rm: cannot create the timer channel: %s\n", strerror(errno));
        return NULL;
    }

    uint64_t period = d->period_ns;
    uint64_t t0 = rt_now_ns();
    long k = 0;
    int was_running = 0;

    while (!d->quit) {
        if (!d->running) {
            struct timespec ts = { 0, 20000000 };  /* 20 ms */
            nanosleep(&ts, NULL);
            was_running = 0;
            continue;
        }
        /* Fresh schedule on start and on any period change, otherwise k * P
         * would point minutes into the past and the loop would sprint to
         * catch up on wake-ups nobody asked for. */
        if (!was_running || period != d->period_ns) {
            period = d->period_ns;
            t0 = rt_now_ns();
            k = 0;
            was_running = 1;
        }

        k++;
        uint64_t deadline = t0 + (uint64_t)k * period;
        if (lp->wait_until(deadline) == -1)
            break;

        int64_t late = (int64_t)(rt_now_ns() - deadline);

        /* Single writer, word sized counters: the control thread updates them
         * without a lock so a reader can never make it wait. */
        d->total++;
        if (late > (int64_t)period)
            d->overruns++;

        ring_push(d, late);
    }

    lp->fini();
    return NULL;
}

/* ------------------------------------------------------------- resmgr I/O */

static int rm_read(resmgr_context_t *ctp, io_read_t *msg, void *ocb)
{
    iofunc_ocb_t *io_ocb = (iofunc_ocb_t *)ocb;
    int status;
    if ((status = iofunc_read_verify(ctp, msg, io_ocb, NULL)) != EOK)
        return status;

    char buf[512];
    int len = render_stats(&g_dev, buf, sizeof buf);

    if (io_ocb->offset >= (off_t)len) {
        MsgReply(ctp->rcvid, 0, NULL, 0);
        return _RESMGR_NOREPLY;
    }

    size_t left = (size_t)len - (size_t)io_ocb->offset;
    size_t nbytes = msg->i.nbytes < left ? msg->i.nbytes : left;

    MsgReply(ctp->rcvid, (int)nbytes, buf + (size_t)io_ocb->offset, nbytes);
    io_ocb->offset += (off_t)nbytes;
    return _RESMGR_NOREPLY;
}

static int rm_write(resmgr_context_t *ctp, io_write_t *msg, void *ocb)
{
    iofunc_ocb_t *io_ocb = (iofunc_ocb_t *)ocb;
    (void)io_ocb;
    int status;
    if ((status = iofunc_write_verify(ctp, msg, io_ocb, NULL)) != EOK)
        return status;

    char buf[128];
    size_t n = msg->i.nbytes;
    if (n >= sizeof buf)
        n = sizeof buf - 1;
    ssize_t got = resmgr_msgread(ctp, buf, n, sizeof(msg->i));
    if (got == -1)
        return errno;
    n = (size_t)got;
    buf[n] = '\0';

    /* strip a trailing newline */
    for (size_t i = 0; i < n; i++) {
        if (buf[i] == '\n' || buf[i] == '\r') {
            buf[i] = '\0';
            break;
        }
    }

    if (!strcmp(buf, "start")) {
        g_dev.running = 1;
        if (!g_dev.started_ns)
            g_dev.started_ns = rt_now_ns();
    } else if (!strcmp(buf, "stop")) {
        g_dev.running = 0;
    } else if (!strncmp(buf, "rate_us=", 8)) {
        long us = strtol(buf + 8, NULL, 10);
        if (us >= 50 && us <= 1000000)
            g_dev.period_ns = (uint64_t)us * 1000ull;
    } else if (!strcmp(buf, "reset")) {
        pthread_mutex_lock(&g_dev.lock);
        g_dev.total = 0;
        g_dev.overruns = 0;
        g_dev.count = 0;
        g_dev.head = 0;
        pthread_mutex_unlock(&g_dev.lock);
    } else {
        MsgError(ctp->rcvid, EINVAL);
        return _RESMGR_NOREPLY;
    }

    MsgReply(ctp->rcvid, (int)n, NULL, 0);
    return _RESMGR_NOREPLY;
}

int main(int argc, char **argv)
{
    const char *path = "/dev/rtlab";
    uint64_t period_ns = 1000000ull;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--path") && i + 1 < argc) {
            path = argv[++i];
        } else if (!strcmp(argv[i], "--period-us") && i + 1 < argc) {
            period_ns = (uint64_t)atoll(argv[++i]) * 1000ull;
        } else if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) {
            printf("usage: rtlab_rm [--path /dev/rtlab] [--period-us 1000]\n");
            return 0;
        }
    }

    rt_init_clock();

    memset(&g_dev, 0, sizeof g_dev);
    g_dev.period_ns = period_ns;
    pthread_mutex_init(&g_dev.lock, NULL);

    dispatch_t *dpp = dispatch_create();
    if (!dpp) {
        fprintf(stderr, "rtlab_rm: dispatch_create failed: %s\n", strerror(errno));
        return 1;
    }

    resmgr_attr_t rattr;
    memset(&rattr, 0, sizeof rattr);
    rattr.nparts_max = 1;
    rattr.msg_max_size = 2048;

    resmgr_connect_funcs_t connect_funcs;
    resmgr_io_funcs_t io_funcs;
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &connect_funcs, _RESMGR_IO_NFUNCS, &io_funcs);
    io_funcs.read = rm_read;
    io_funcs.write = rm_write;

    iofunc_attr_init(&g_dev.attr, S_IFCHR | 0666, NULL, NULL);

    if (resmgr_attach(dpp, &rattr, path, _FTYPE_ANY, 0, &connect_funcs, &io_funcs,
                      &g_dev.attr) == -1) {
        fprintf(stderr, "rtlab_rm: cannot attach %s: %s\n", path, strerror(errno));
        return 1;
    }

    dispatch_context_t *ctp = dispatch_context_alloc(dpp);
    if (!ctp) {
        fprintf(stderr, "rtlab_rm: dispatch_context_alloc failed\n");
        return 1;
    }

    pthread_t ct;
    if (pthread_create(&ct, NULL, control_thread, &g_dev) != 0) {
        fprintf(stderr, "rtlab_rm: cannot start the control thread\n");
        return 1;
    }

    printf("rtlab_rm: %s is up, period %llu ns\n", path, (unsigned long long)period_ns);
    printf("try: echo start > %s ; cat %s\n", path, path);

    for (;;) {
        /* dispatch_block returns the context it was given, or NULL on an
         * error such as an interrupting signal.  dispatch_handler takes only
         * the context; it already knows which dispatch handle it belongs to. */
        if (dispatch_block(ctp) == NULL)
            continue;
        (void)dispatch_handler(ctp);
    }

    return 0;
}

#else /* development host */

#include <stdio.h>

int main(void)
{
    fprintf(stderr, "rtlab_rm is QNX only: it needs the QNX dispatch and iofunc frameworks.\n"
                    "Build it on the target with: make\n");
    return 1;
}

#endif
