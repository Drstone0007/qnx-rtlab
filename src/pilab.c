/*
 * pilab - priority inheritance, measured.
 *
 * Three SCHED_FIFO threads:
 *
 *   LOW   prio 12  takes the mutex and holds it for --hold-us
 *   MED   prio 20  runs CPU work that preempts LOW but never wants the mutex
 *   HIGH  prio 30  wants the mutex, and needs it now
 *
 * With PTHREAD_PRIO_NONE, HIGH is stuck behind MED for as long as MED runs:
 * the classic unbounded priority inversion.  With PTHREAD_PRIO_INHERIT, LOW
 * inherits HIGH's priority, cannot be preempted by MED, and HIGH waits only
 * for the remainder of the critical section.
 *
 * The difference between the two column tops in the resulting chart is the
 * reason people put this on a real-time OS.
 */
#include "rtlab.h"

#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#define PRIO_LOW   12
#define PRIO_MED   20
#define PRIO_HIGH  30

static pthread_mutex_t g_mutex;
static uint64_t        g_t0;
static volatile int    g_go;

static int     g_attempts = 30;
static uint64_t g_period_ns = 20000000ull;  /* 20 ms slot per attempt */
static uint64_t g_hold_ns = 3000000ull;     /* LOW holds the lock 3 ms */
static uint64_t g_med_ns = 12000000ull;     /* MED hogs a core for 12 ms */

static int64_t *g_block;                    /* HIGH's wait per attempt */
static int      g_cpu = 0;                  /* all three threads share one CPU */

static const uint64_t OFF_LOW  = 200000ull;   /* 0.2 ms into the slot */
static const uint64_t OFF_MED  = 600000ull;   /* 0.6 ms */
static const uint64_t OFF_HIGH = 1500000ull;  /* 1.5 ms */

static void wait_slot(int attempt, uint64_t offset_ns)
{
    uint64_t deadline = g_t0 + (uint64_t)attempt * g_period_ns + offset_ns;
    while (!g_go)
        rt_sleep_until(rt_now_ns() + 100000ull);
    rt_sleep_until(deadline);
}

static void become(const char *who, int prio)
{
    if (rt_set_realtime(prio) == -1)
        fprintf(stderr, "pilab: %s: cannot set SCHED_FIFO %d (%s); the experiment needs it\n",
                who, prio, strerror(errno));
    if (g_cpu >= 0 && rt_pin_cpu((unsigned)g_cpu) == -1)
        fprintf(stderr, "pilab: %s: cannot pin to cpu %d\n", who, g_cpu);
}

static void *thread_low(void *arg)
{
    (void)arg;
    become("low", PRIO_LOW);
    for (int a = 0; a < g_attempts; a++) {
        wait_slot(a, OFF_LOW);
        pthread_mutex_lock(&g_mutex);
        rt_spin_work(g_hold_ns);
        pthread_mutex_unlock(&g_mutex);
    }
    return NULL;
}

static void *thread_med(void *arg)
{
    (void)arg;
    become("med", PRIO_MED);
    for (int a = 0; a < g_attempts; a++) {
        wait_slot(a, OFF_MED);
        rt_spin_work(g_med_ns);
    }
    return NULL;
}

static void *thread_high(void *arg)
{
    (void)arg;
    become("high", PRIO_HIGH);
    for (int a = 0; a < g_attempts; a++) {
        wait_slot(a, OFF_HIGH);
        uint64_t before = rt_now_ns();
        pthread_mutex_lock(&g_mutex);
        uint64_t after = rt_now_ns();
        pthread_mutex_unlock(&g_mutex);
        g_block[a] = (int64_t)(after - before);
    }
    return NULL;
}

static int run_protocol(const char *proto, int inherit, const char *out)
{
    pthread_mutexattr_t mattr;
    pthread_mutexattr_init(&mattr);
    pthread_mutexattr_setprotocol(&mattr, inherit ? PTHREAD_PRIO_INHERIT : PTHREAD_PRIO_NONE);

    if (pthread_mutex_init(&g_mutex, &mattr) != 0) {
        fprintf(stderr, "pilab: cannot create the mutex (%s)\n", proto);
        return -1;
    }

    g_block = (int64_t *)calloc((size_t)g_attempts, sizeof(int64_t));
    if (!g_block) {
        fprintf(stderr, "pilab: out of memory\n");
        return -1;
    }
    for (int i = 0; i < g_attempts; i++)
        g_block[i] = -1;

    g_go = 0;
    g_t0 = rt_now_ns() + 50000000ull;   /* 50 ms of head room to start */

    pthread_t tl, tm, th;
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, 256 * 1024);

    if (pthread_create(&tl, &a, thread_low, NULL) ||
        pthread_create(&tm, &a, thread_med, NULL) ||
        pthread_create(&th, &a, thread_high, NULL)) {
        fprintf(stderr, "pilab: cannot start threads\n");
        return -1;
    }
    pthread_attr_destroy(&a);

    g_go = 1;
    pthread_join(tl, NULL);
    pthread_join(tm, NULL);
    pthread_join(th, NULL);

    sample_buf b;
    sb_init(&b, (size_t)g_attempts);
    for (int i = 0; i < g_attempts; i++)
        if (g_block[i] >= 0)
            sb_push(&b, g_block[i]);
    sb_sort(&b);

    char csv_path[512];
    if (out) {
        char dir[512];
        snprintf(dir, sizeof dir, "%s", out);
        (void)mkdir(dir, 0777);
        snprintf(csv_path, sizeof csv_path, "%s/pilab-%s.csv", out, proto);
        FILE *csv = fopen(csv_path, "w");
        if (csv) {
            fprintf(csv, "# pilab protocol=%s attempts=%d period_ns=%llu hold_ns=%llu med_ns=%llu\n",
                    proto, g_attempts, (unsigned long long)g_period_ns,
                    (unsigned long long)g_hold_ns, (unsigned long long)g_med_ns);
            fprintf(csv, "attempt,block_ns\n");
            for (int i = 0; i < g_attempts; i++)
                fprintf(csv, "%d,%lld\n", i, (long long)g_block[i]);
            fclose(csv);
        }

        snprintf(csv_path, sizeof csv_path, "%s/pilab-%s.json", out, proto);
        FILE *jf = fopen(csv_path, "w");
        if (jf) {
            fprintf(jf,
                    "{\"tool\":\"pilab\",\"protocol\":\"%s\",\"attempts\":%d,"
                    "\"period_ns\":%llu,\"hold_ns\":%llu,\"med_ns\":%llu,\"block_ns\":",
                    proto, g_attempts, (unsigned long long)g_period_ns,
                    (unsigned long long)g_hold_ns, (unsigned long long)g_med_ns);
            sb_json(jf, &b);
            fprintf(jf, "}\n");
            fclose(jf);
        }
    }

    printf("%-8s HIGH blocked: p50 %.2f ms  p99 %.2f ms  max %.2f ms\n", proto,
           (double)sb_pct(&b, 50.0) / 1e6, (double)sb_pct(&b, 99.0) / 1e6,
           (double)sb_max(&b) / 1e6);

    sb_free(&b);
    free(g_block);
    g_block = NULL;
    pthread_mutex_destroy(&g_mutex);
    pthread_mutexattr_destroy(&mattr);
    return 0;
}

static void usage(void)
{
    printf("pilab - priority inheritance experiment\n"
           "\n"
           "usage: pilab [--protocol none|inherit|both] [--attempts N] [--out DIR]\n"
           "\n"
           "  --hold-us N   how long the low priority thread holds the lock (3000)\n"
           "  --med-us N    how long the middle thread hogs the CPU (12000)\n"
           "  --cpu N       CPU all three threads share, -1 to let them float (0)\n"
           "\n"
           "Both protocols on a quiet machine should print the same p50 when the\n"
           "load thread is shorter than the critical section, and very different\n"
           "numbers when it is longer.  That difference is unbounded inversion.\n");
}

int main(int argc, char **argv)
{
    const char *which = "both";
    const char *out = NULL;

    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        const char *v = (i + 1 < argc) ? argv[i + 1] : NULL;
        if (!strcmp(a, "--help") || !strcmp(a, "-h")) {
            usage();
            return 0;
        } else if (!strcmp(a, "--protocol") && v) {
            which = v;
            i++;
        } else if (!strcmp(a, "--out") && v) {
            out = v;
            i++;
        } else if (!strcmp(a, "--attempts") && v) {
            g_attempts = atoi(v);
            i++;
        } else if (!strcmp(a, "--hold-us") && v) {
            g_hold_ns = (uint64_t)atoll(v) * 1000ull;
            i++;
        } else if (!strcmp(a, "--med-us") && v) {
            g_med_ns = (uint64_t)atoll(v) * 1000ull;
            i++;
        } else if (!strcmp(a, "--cpu") && v) {
            g_cpu = atoi(v);
            i++;
        } else {
            fprintf(stderr, "pilab: unknown option %s\n", a);
            return 2;
        }
    }
    if (g_attempts <= 0)
        g_attempts = 1;

    printf("RTLab pilab  platform=%s\n", 
#ifdef __QNX__
           "qnx"
#else
           "devhost"
#endif
    );
    printf("epoch: LOW holds %llu us, MED hogs %llu us, slot %llu us\n",
           (unsigned long long)(g_hold_ns / 1000), (unsigned long long)(g_med_ns / 1000),
           (unsigned long long)(g_period_ns / 1000));

    int rc = 0;
    if (!strcmp(which, "none") || !strcmp(which, "both"))
        rc |= run_protocol("none", 0, out) == -1;
    if (!strcmp(which, "inherit") || !strcmp(which, "both"))
        rc |= run_protocol("inherit", 1, out) == -1;
    return rc;
}
