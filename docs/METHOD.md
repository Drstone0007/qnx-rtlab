# Method

What RTLab measures, how, and what the numbers do not prove. Written so a
reviewer can check the claims without reading all of the C.

## The one metric that matters

For a periodic task with period `P`, iteration `k` has an **ideal deadline**

```
deadline(k) = t0 + k * P
```

and the thread is supposed to start working at that instant. The quantity
recorded is **lateness**:

```
lateness(k) = now(k) - deadline(k)
```

Negative means the thread woke early, positive means late, and a lateness
larger than `P` means the next deadline has already been compromised. That
last case is counted separately as an **overrun**, because it is the only
number with a physical meaning: a missed control cycle.

The alternative, `sleep(P)` measured from the previous wake-up, hides the
problem: every period inherits the work time and the timer overhead of the
one before it, so lateness grows without bound while the loop looks busy.
That is the `naive` mode, and it is in the comparison on purpose.

## What each mode does

| mode | wait primitive | wake-up path |
|---|---|---|
| `pulse` | `TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE, ...)` then `MsgReceivePulse` | kernel timer fires, pulse is delivered into the blocked receive, thread runs at its own priority |
| `posix` | `timer_create(CLOCK_MONOTONIC)` with `SIGEV_SIGNAL`, `sigwaitinfo` | kernel timer fires, signal is queued, thread returns from `sigwaitinfo` |
| `sleep` | `nanosleep()` until the absolute deadline | thread sleeps, kernel wakes it at the deadline |
| `naive` | `nanosleep(P)` | as above, but the deadline is recomputed from "now" |
| `spin` | `while (ClockCycles() < deadline)` | no kernel involvement at all |

All five receive absolute deadlines from the same driver loop, so the driver,
the CSV writer and the statistics are identical between modes. The only
variable is the wait.

## How time is taken

- **Deadlines and lateness**: `clock_gettime(CLOCK_MONOTONIC)` in nanoseconds.
  This is the same clock the QNX timer is armed against, so the comparison is
  apples to apples.
- **Intervals and work time**: `ClockCycles()`, the free-running cycle counter
  (the TSC on x86, the generic timer on ARM), scaled with
  `SYSPAGE_ENTRY(qtime)->cycles_per_sec`. The counter is what makes
  sub-microsecond resolution possible; `clock_gettime` alone would not show
  the difference between 300 ns and 900 ns of wake-up work.

## Sampling discipline

- 500 warm-up iterations are discarded by default. The first wake-up after a
  cold start is not representative.
- The reported set is the full remaining sample set, not an average of
  averages: percentiles are computed on the sorted raw values.
- p50, p90, p99, p99.9 and max are reported. p50 alone flatters every
  strategy; max alone is dominated by a single unrelated interrupt.
- Every run writes the raw samples to CSV, so anyone can recompute the
  statistics differently.

## Reading the charts

`report/jitter-cdf.svg` is the honest one: for each strategy, the fraction of
wake-ups that arrived within a given lateness. A curve that hugs the left is
good. The interesting part is where each curve turns into a long tail,
because that tail is the probability of missing a deadline.

`report/jitter-bars.svg` compresses the same data to p50/p99/p99.9/max on a log
axis, so the tail is visible next to the median instead of hidden by it.

`report/pilab.svg` is a different experiment: how long the high priority
thread waits for a mutex, with and without inheritance.

## Threats to validity

Stated plainly, because a measurement report that hides these is marketing:

- **Virtual machines add jitter.** QEMU on a busy laptop will show tails that
  a target board does not. Compare strategies measured in the same session,
  on the same machine, with the same load. Do not compare across machines.
- **Host load leaks in.** The host scheduler, other applications and power
  management all move the tail. Close what you can, keep the load identical
  between modes, and say so.
- **Affinity matters.** Threads that float between cores see per-core
  differences and migration cost. `--cpu 0` pins the measurement thread;
  the priority inversion experiment pins all three threads, because with
  spare cores the threads never contend and the experiment proves nothing.
- **Priority must actually apply.** If `SCHED_FIFO` is refused, every mode
  degrades into an ordinary process and the comparison tells you nothing. The
  tool prints a warning when that happens. It is not a cosmetic warning.
- **One sample set per mode.** There is no confidence interval machinery
  here. For a submission, run the suite three times and show the run you
  report, or show all three.

## What this does not prove

RTLab is a measurement tool, not a certification. It shows how a scheduling
strategy behaves on a given system, under the load you gave it. It does not
prove that a control loop is safe, that a device meets a medical standard, or
that a worst case will never occur. For that you need the QNX safety
documentation, a hardware watchdog, and a lot more than one evening.
