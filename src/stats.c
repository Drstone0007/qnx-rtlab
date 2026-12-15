/*
 * RTLab - sample buffers and the statistics that matter for real-time work.
 *
 * Percentiles, not averages.  An average latency of 40 us tells you nothing
 * if one wakeup in a thousand arrives 8 ms late, and that single wakeup is
 * the one that misses a control deadline.
 */
#include "rtlab.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

int sb_init(sample_buf *b, size_t cap)
{
    if (cap == 0)
        cap = 1024;
    b->v = (int64_t *)malloc(cap * sizeof(int64_t));
    if (!b->v)
        return -1;
    b->n = 0;
    b->cap = cap;
    return 0;
}

void sb_free(sample_buf *b)
{
    free(b->v);
    b->v = NULL;
    b->n = 0;
    b->cap = 0;
}

int sb_push(sample_buf *b, int64_t x)
{
    if (b->n == b->cap) {
        size_t ncap = b->cap * 2;
        int64_t *nv = (int64_t *)realloc(b->v, ncap * sizeof(int64_t));
        if (!nv)
            return -1;
        b->v = nv;
        b->cap = ncap;
    }
    b->v[b->n++] = x;
    return 0;
}

static int cmp_i64(const void *a, const void *b)
{
    int64_t x = *(const int64_t *)a;
    int64_t y = *(const int64_t *)b;
    return (x > y) - (x < y);
}

void sb_sort(sample_buf *b)
{
    if (b->n > 1)
        qsort(b->v, b->n, sizeof(int64_t), cmp_i64);
}

int64_t sb_min(const sample_buf *b)
{
    return b->n ? b->v[0] : 0;
}

int64_t sb_max(const sample_buf *b)
{
    return b->n ? b->v[b->n - 1] : 0;
}

int64_t sb_pct(const sample_buf *b, double p)
{
    if (b->n == 0)
        return 0;
    if (p <= 0.0)
        return b->v[0];
    if (p >= 100.0)
        return b->v[b->n - 1];
    double idx = (p / 100.0) * (double)(b->n - 1);
    size_t i = (size_t)(idx + 0.5);
    if (i >= b->n)
        i = b->n - 1;
    return b->v[i];
}

double sb_mean(const sample_buf *b)
{
    if (b->n == 0)
        return 0.0;
    double sum = 0.0;
    for (size_t i = 0; i < b->n; i++)
        sum += (double)b->v[i];
    return sum / (double)b->n;
}

double sb_stddev(const sample_buf *b)
{
    if (b->n < 2)
        return 0.0;
    double m = sb_mean(b);
    double acc = 0.0;
    for (size_t i = 0; i < b->n; i++) {
        double d = (double)b->v[i] - m;
        acc += d * d;
    }
    return sqrt(acc / (double)(b->n - 1));
}

void sb_json(FILE *f, const sample_buf *b)
{
    fprintf(f,
            "{\"n\":%zu,\"min\":%lld,\"p50\":%lld,\"p90\":%lld,\"p99\":%lld,"
            "\"p999\":%lld,\"max\":%lld,\"mean\":%.1f,\"stddev\":%.1f}",
            b->n,
            (long long)sb_min(b),
            (long long)sb_pct(b, 50.0),
            (long long)sb_pct(b, 90.0),
            (long long)sb_pct(b, 99.0),
            (long long)sb_pct(b, 99.9),
            (long long)sb_max(b),
            sb_mean(b),
            sb_stddev(b));
}

void sb_ascii_hist(FILE *f, const sample_buf *b, int rows)
{
    if (b->n == 0 || rows < 3)
        return;

    int64_t lo = sb_min(b);
    int64_t hi = sb_max(b);
    if (hi <= lo) {
        fprintf(f, "  all %zu samples at %lld ns\n", b->n, (long long)lo);
        return;
    }

    /* Buckets of equal width, capped so the picture stays readable. */
    int bins = rows * 2;
    size_t *count = (size_t *)calloc((size_t)bins, sizeof(size_t));
    if (!count)
        return;
    double width = (double)(hi - lo) / (double)bins;

    for (size_t i = 0; i < b->n; i++) {
        int idx = (int)(((double)(b->v[i] - lo)) / width);
        if (idx < 0)
            idx = 0;
        if (idx >= bins)
            idx = bins - 1;
        count[idx]++;
    }

    size_t peak = 1;
    for (int i = 0; i < bins; i++)
        if (count[i] > peak)
            peak = count[i];

    for (int i = 0; i < bins; i++) {
        int bar = (int)((double)count[i] / (double)peak * (double)rows + 0.5);
        int64_t from = lo + (int64_t)(width * (double)i);
        fprintf(f, "  %8lld ns |", (long long)from);
        for (int j = 0; j < bar; j++)
            fputc('#', f);
        fprintf(f, " %zu\n", count[i]);
    }
    free(count);
}
