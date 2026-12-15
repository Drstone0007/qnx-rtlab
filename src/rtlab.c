/*
 * RTLab - benchmark driver.
 *
 * Runs one wait strategy against a fixed absolute schedule and records, for
 * every wakeup:
 *
 *   lateness_ns   how late (or early) the thread actually woke up compared
 *                 with its ideal deadline.  Negative means early.
 *   interval_ns   measured distance to the previous wakeup, from the CPU
 *                 cycle counter.  Shows period stability independently of
 *                 the lateness metric.
 *   work_ns       time spent in the simulated control step.
 *   overrun       1 if lateness exceeded one full period, i.e. the deadline
 *                 was missed and the next period is already compromised.
 *
 * Output: one CSV per mode plus a summary JSON, both written into --out.
 */
#include "rtlab.h"

#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef __QNX__
#include <sys/neutrino.h>
#endif

typedef struct {
    const char *mode;        /* single mode, or "all"                     */
    const char *out;         /* output directory, or NULL for terminal    */
    uint64_t    period_ns;
    long        iters;
    long        warmup;
    uint64_t    work_ns;
    int         prio;
    int         hogs;
    int         hog_prio;
    int         cpu;
    int         quiet;
} opts_t;

static void usage(void)
{
    printf(
        "RTLab %s - real-time jitter measurement lab for QNX 8.0\n"
        "\n"
        "usage: rtlab [options]\n"
        "\n"
        "  --mode NAME      pulse | posix | sleep | naive | spin | all (default: pulse)\n"
        "  --period-us N    period in microseconds (default: 1000, i.e. 1 kHz)\n"
        "  --iterations N   measured iterations (default: 20000)\n"
        "  --warmup N       iterations to discard first (default: 500)\n"
        "  --work-us N      simulated control work per period (default: 0)\n"
        "  --prio N         SCHED_FIFO priority, 0 keeps the inherited one (default: 63)\n"
        "  --hog N          background load threads (default: 0)\n"
        "  --hog-prio N     priority of the load threads (default: 10)\n"
        "  --cpu N          pin to one CPU, -1 to leave it to the scheduler (default: -1)\n"
        "  --out DIR        write DIR/<mode>.csv and DIR/<mode>.json\n"
        "  --quiet          no ASCII histogram\n"
        "  --help           this text\n"
        "\n"
        "example: rtlab --mode all --period-us 1000 --iterations 20000 --out results\n",
        RTLAB_VERSION);
}

static int parse_i(const char *s, long *out)
{
    char *end = NULL;
    errno = 0;
    long v = strtol(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0')
        return -1;
    *out = v;
    return 0;
}

static void fmt_ns(char *buf, size_t len, int64_t ns)
{
    double v = (double)ns;
    if (v < 0)
        v = -v;
    if (v < 1000.0)
        snprintf(buf, len, "%lld ns", (long long)ns);
    else if (v < 1000000.0)
        snprintf(buf, len, "%.2f us", (double)ns / 1000.0);
    else
        snprintf(buf, len, "%.2f ms", (double)ns / 1000000.0);
}

static int mkdir_p(const char *path)
{
    char tmp[512];
    size_t len = strlen(path);
    if (len == 0 || len >= sizeof tmp)
        return -1;
    memcpy(tmp, path, len + 1);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/' || *p == '\\') {
            *p = '\0';
            (void)mkdir(tmp, 0777);
            *p = '/';
        }
    }
    if (mkdir(tmp, 0777) == -1 && errno != EEXIST)
        return -1;
    return 0;
}

static int run_mode(const rtloop_t *lp, const opts_t *o)
{
    sample_buf lateness, interval, work;
    if (sb_init(&lateness, (size_t)o->iters) || sb_init(&interval, (size_t)o->iters) ||
        sb_init(&work, (size_t)o->iters)) {
        fprintf(stderr, "rtlab: out of memory\n");
        return -1;
    }

    char csv_path[512];
    FILE *csv = NULL;
    if (o->out) {
        if (mkdir_p(o->out) == -1) {
            fprintf(stderr, "rtlab: cannot create %s: %s\n", o->out, strerror(errno));
            return -1;
        }
        snprintf(csv_path, sizeof csv_path, "%s/%s.csv", o->out, lp->name);
        csv = fopen(csv_path, "w");
        if (!csv) {
            fprintf(stderr, "rtlab: cannot write %s: %s\n", csv_path, strerror(errno));
            return -1;
        }
        fprintf(csv,
                "# rtlab %s mode=%s period_ns=%llu iters=%ld warmup=%ld prio=%d "
                "hogs=%d hog_prio=%d work_ns=%llu platform=%s cycles_per_sec=%llu\n",
                RTLAB_VERSION, lp->name, (unsigned long long)o->period_ns, o->iters,
                o->warmup, o->prio, o->hogs, o->hog_prio, (unsigned long long)o->work_ns,
#ifdef __QNX__
                "qnx",
#else
                "devhost",
#endif
                (unsigned long long)rt_cycles_per_sec());
        fprintf(csv, "iter,lateness_ns,interval_ns,work_ns,overrun\n");
    }

    if (lp->init(o->period_ns, o->prio) == -1) {
        fprintf(stderr, "rtlab: %s: init failed: %s\n", lp->name, strerror(errno));
        if (csv)
            fclose(csv);
        sb_free(&lateness);
        sb_free(&interval);
        sb_free(&work);
        return -1;
    }

    long total = o->warmup + o->iters;
    long overruns = 0;
    uint64_t t0 = rt_now_ns();
    uint64_t prev_cycles = 0;

    for (long k = 1; k <= total; k++) {
        uint64_t deadline = t0 + (uint64_t)k * o->period_ns;

        if (lp->wait_until(deadline) == -1) {
            fprintf(stderr, "rtlab: %s: wait failed at %ld: %s\n", lp->name, k,
                    strerror(errno));
            break;
        }

        uint64_t now = rt_now_ns();
        int64_t late = (int64_t)(now - deadline);

        uint64_t cycles = ClockCycles();
        int64_t iv = prev_cycles ? (int64_t)rt_cycles_to_ns(cycles - prev_cycles) : 0;
        prev_cycles = cycles;

        uint64_t wstart = ClockCycles();
        if (o->work_ns)
            rt_spin_work(o->work_ns);
        uint64_t wns = (uint64_t)rt_cycles_to_ns(ClockCycles() - wstart);

        if (k <= o->warmup)
            continue;

        if (late > (int64_t)o->period_ns)
            overruns++;

        sb_push(&lateness, late);
        if (iv > 0)
            sb_push(&interval, iv);
        sb_push(&work, (int64_t)wns);

        if (csv)
            fprintf(csv, "%ld,%lld,%lld,%llu,%d\n", k, (long long)late, (long long)iv,
                    (unsigned long long)wns, late > (int64_t)o->period_ns ? 1 : 0);
    }

    lp->fini();
    if (csv)
        fclose(csv);

    sb_sort(&lateness);
    sb_sort(&interval);
    sb_sort(&work);

    char p50[32], p99[32], p999[32], mx[32];
    fmt_ns(p50, sizeof p50, sb_pct(&lateness, 50.0));
    fmt_ns(p99, sizeof p99, sb_pct(&lateness, 99.0));
    fmt_ns(p999, sizeof p999, sb_pct(&lateness, 99.9));
    fmt_ns(mx, sizeof mx, sb_max(&lateness));

    printf("%-6s %-38s p50 %-10s p99 %-10s p99.9 %-10s max %-10s overrun %ld\n",
           lp->name, lp->title, p50, p99, p999, mx, overruns);

    if (!o->quiet)
        sb_ascii_hist(stdout, &lateness, 12);

    if (o->out) {
        char json_path[512];
        snprintf(json_path, sizeof json_path, "%s/%s.json", o->out, lp->name);
        FILE *jf = fopen(json_path, "w");
        if (jf) {
            fprintf(jf,
                    "{\n"
                    "  \"tool\": \"rtlab\",\n"
                    "  \"version\": \"%s\",\n"
                    "  \"mode\": \"%s\",\n"
                    "  \"title\": \"%s\",\n"
                    "  \"platform\": \"%s\",\n"
                    "  \"period_ns\": %llu,\n"
                    "  \"iterations\": %ld,\n"
                    "  \"warmup\": %ld,\n"
                    "  \"prio\": %d,\n"
                    "  \"hogs\": %d,\n"
                    "  \"hog_prio\": %d,\n"
                    "  \"work_ns\": %llu,\n"
                    "  \"cycles_per_sec\": %llu,\n"
                    "  \"overruns\": %ld,\n"
                    "  \"lateness_ns\": ",
                    RTLAB_VERSION, lp->name, lp->title,
#ifdef __QNX__
                    "qnx",
#else
                    "devhost",
#endif
                    (unsigned long long)o->period_ns, o->iters, o->warmup, o->prio, o->hogs,
                    o->hog_prio, (unsigned long long)o->work_ns,
                    (unsigned long long)rt_cycles_per_sec(), overruns);
            sb_json(jf, &lateness);
            fprintf(jf, ",\n  \"interval_ns\": ");
            sb_json(jf, &interval);
            fprintf(jf, ",\n  \"work_ns_measured\": ");
            sb_json(jf, &work);
            fprintf(jf, "\n}\n");
            fclose(jf);
        }
    }

    sb_free(&lateness);
    sb_free(&interval);
    sb_free(&work);
    return 0;
}

int main(int argc, char **argv)
{
    opts_t o;
    memset(&o, 0, sizeof o);
    o.mode = "pulse";
    o.period_ns = 1000000ull;
    o.iters = 20000;
    o.warmup = 500;
    o.prio = 63;
    o.hogs = 0;
    o.hog_prio = 10;
    o.cpu = -1;

    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        const char *v = (i + 1 < argc) ? argv[i + 1] : NULL;
        long n = 0;

        if (!strcmp(a, "--help") || !strcmp(a, "-h")) {
            usage();
            return 0;
        } else if (!strcmp(a, "--quiet")) {
            o.quiet = 1;
        } else if (!strcmp(a, "--mode") && v) {
            o.mode = v;
            i++;
        } else if (!strcmp(a, "--out") && v) {
            o.out = v;
            i++;
        } else if (!strcmp(a, "--period-us") && v && parse_i(v, &n) == 0) {
            o.period_ns = (uint64_t)n * 1000ull;
            i++;
        } else if (!strcmp(a, "--iterations") && v && parse_i(v, &n) == 0) {
            o.iters = n;
            i++;
        } else if (!strcmp(a, "--warmup") && v && parse_i(v, &n) == 0) {
            o.warmup = n;
            i++;
        } else if (!strcmp(a, "--work-us") && v && parse_i(v, &n) == 0) {
            o.work_ns = (uint64_t)n * 1000ull;
            i++;
        } else if (!strcmp(a, "--prio") && v && parse_i(v, &n) == 0) {
            o.prio = (int)n;
            i++;
        } else if (!strcmp(a, "--hog") && v && parse_i(v, &n) == 0) {
            o.hogs = (int)n;
            i++;
        } else if (!strcmp(a, "--hog-prio") && v && parse_i(v, &n) == 0) {
            o.hog_prio = (int)n;
            i++;
        } else if (!strcmp(a, "--cpu") && v && parse_i(v, &n) == 0) {
            o.cpu = (int)n;
            i++;
        } else {
            fprintf(stderr, "rtlab: unknown or incomplete option: %s\n", a);
            usage();
            return 2;
        }
    }

    if (o.iters <= 0 || o.period_ns == 0) {
        fprintf(stderr, "rtlab: period and iterations must be positive\n");
        return 2;
    }

    rt_init_clock();

    printf("RTLab %s  platform=%s  cycles_per_sec=%llu\n", RTLAB_VERSION,
#ifdef __QNX__
           "qnx",
#else
           "devhost",
#endif
           (unsigned long long)rt_cycles_per_sec());

    if (o.prio > 0) {
        if (rt_set_realtime(o.prio) == -1)
            fprintf(stderr,
                    "rtlab: warning: could not switch to SCHED_FIFO %d (%s). "
                    "Numbers will not look real-time.\n",
                    o.prio, strerror(errno));
    }

    if (o.cpu >= 0 && rt_pin_cpu((unsigned)o.cpu) == -1)
        fprintf(stderr, "rtlab: warning: could not pin to cpu %d: %s\n", o.cpu,
                strerror(errno));

    if (o.hogs > 0) {
        if (rt_hog_start(o.hogs, o.hog_prio) == -1) {
            fprintf(stderr, "rtlab: cannot start load threads: %s\n", strerror(errno));
            return 1;
        }
    }

    int rc = 0;
    if (!strcmp(o.mode, "all")) {
        for (size_t i = 0; i < rtloop_count(); i++) {
            const rtloop_t *lp = rtloop_at(i);
            if (run_mode(lp, &o) == -1)
                rc = 1;
        }
    } else {
        const rtloop_t *lp = rtloop_lookup(o.mode);
        if (!lp) {
            fprintf(stderr, "rtlab: no such mode: %s\n", o.mode);
            return 2;
        }
        rc = run_mode(lp, &o) == -1 ? 1 : 0;
    }

    rt_hog_stop();
    return rc;
}
