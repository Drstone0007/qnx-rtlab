# RTLab

**Five ways to wait for a deadline, built for QNX 8.0.**

A real-time control loop is judged by the worst wake-up, not the average one.
RTLab runs the same 1 kHz loop five different ways, records every wake-up on
the cycle counter, and prints the distribution. It also builds the same loop
into a QNX resource manager (`/dev/rtlab`) and demonstrates priority
inversion, the failure mode that quietly breaks medical and robotics systems.

Built for the QNX Global Hackathon, Robotics & Medical category.

```ascii
   period 1 ms
   |---------|---------|---------|---------|---------|
   ^         ^         ^         ^         ^         ^      ideal deadlines
            /\        /\        /\        /\        /
           /  \      /  \      /  \      /  \      /        actual wake-ups
          /    \    /    \    /    \    /    \    /
       lateness --------------------------------------------------->  p99, p99.9, max
```

## The five strategies

| mode | how it waits | what it shows |
|---|---|---|
| `pulse` | `timer_create()` with a QNX `SIGEV_PULSE` expiry + `MsgReceivePulse()` on a channel | QNX path: the kernel timer delivers a pulse to the waiting thread, no signal delivery |
| `posix` | POSIX `timer_create()` with `SIGEV_SIGNAL` + `sigwaitinfo()` | portable: timer expiry raises a signal, the thread returns from `sigwaitinfo()` |
| `sleep` | `nanosleep()` onto an absolute deadline | portable, no drift, but only as good as the sleep timer |
| `naive` | `nanosleep(period)` every iteration | the classic first attempt: work time and sleep overhead pile up into the period |
| `spin` | busy wait on `ClockCycles()` | the latency floor, at the cost of a whole core |

Every mode waits for the same absolute deadline, so the comparison is fair:
the only difference is how the operating system is asked to wake the thread.

## Quick start on QNX

```sh
# 1. QNX SDP 8.0 environment (from your SDP install directory)
source ~/qnx800/qnxsdp-env.sh          # Windows: C:\qnx800\qnxsdp-env.bat

# 2. build for x86_64 (or TARGET=gcc_ntoaarch64le for a Pi 5)
make

# 3. copy to the target and run in real time
scp build/gcc_ntox86_64/rtlab qnxuser@<target-ip>:/data/home/qnxuser/
ssh qnxuser@<target-ip>
./rtlab --mode all --period-us 1000 --iterations 20000 --out results
```

No hardware? The SDP can generate a QNX virtual machine for you: see
[docs/BUILD.md](docs/BUILD.md) for the exact steps and how to get the VM's IP
address. Host matters here: `mkqnximage --type=qemu` is documented for Ubuntu
hosts only; on Windows use `--type=vbox` or `--type=vmware`, or run the Linux
SDP inside Ubuntu.

## What you get

One line per strategy, plus a full sample file for every wake-up:

```text
$ ./rtlab --mode all --period-us 1000 --iterations 20000 --out results
RTLab 1.0.0  platform=qnx  cycles_per_sec=<from the system page>
<mode>  <title>   p50 <..>  p99 <..>  p99.9 <..>  max <..>  overrun <count>
```

The example numbers are deliberately left out of this repository. A measured
number that was not taken on QNX does not belong in a submission, and a
number taken in a virtual machine on a busy laptop says more about the laptop
than about the operating system. Run the tool and fill in your own:

Per mode you get `results/<mode>.csv`, one row per wake-up
(`iter,lateness_ns,interval_ns,work_ns,overrun`), and `results/<mode>.json`
with the summary. Then:

```sh
python3 tools/rtreport.py results --out report
```

which writes `report/report.md` plus SVG charts: the cumulative distribution
of lateness, a p50/p99/p99.9/max comparison, and the priority inversion chart.
Standard library only, nothing to install.

## The resource manager

`rtlab_rm` wraps the same loop in a QNX resource manager, so the measurement
service is a path in the namespace instead of a program you have to babysit:

```sh
./rtlab_rm &                 # attaches /dev/rtlab
echo start > /dev/rtlab      # arm the control loop
cat /dev/rtlab               # live statistics
echo rate_us=2000 > /dev/rtlab
echo stop > /dev/rtlab
```

```text
device:   /dev/rtlab
state:    running
period:   1000000 ns
samples:  {total} total, {n} in window, {dropped} dropped
overruns: {count}
lateness: p50 {p50} us, p99 {p99} us, max {max} us, mean {mean} us
```

This is the pattern a robotics or medical team actually ships: a named node,
a dispatch loop, and a control thread that does not answer clients itself.
Reading the stats does not make the control thread wait either: it pushes a
sample with `pthread_mutex_trylock`, and if a reader happens to hold the lock,
the sample is dropped and counted rather than waited for. A missing data point
is cheap. A missed deadline is not.

## Priority inversion

`pilab` runs three threads on one CPU: LOW holds a mutex, MED hogs the CPU and
never touches the mutex, HIGH needs the mutex now. With the default mutex
protocol HIGH waits for MED: unbounded inversion. With `PTHREAD_PRIO_INHERIT`
LOW inherits HIGH's priority, cannot be preempted by MED, and HIGH waits only
for the rest of the critical section.

```sh
./pilab --attempts 30 --out results
# Real QNX VM run, 30 attempts:
# none     HIGH blocked: p99 12.75 ms  max 12.75 ms
# inherit  HIGH blocked: p99  0.21 ms  max  0.21 ms
```

Measured on the generated x86_64 QNX VirtualBox target. Inheritance reduced
the p99 blocked wait by about 60x in the 30-attempt run.

## Evidence of QNX use

Reviewers can start here:

| what | where |
|---|---|
| QNX-only wake-up path (channels, timer pulses, `SIGEV_PULSE_INIT`, `MsgReceivePulse`) | `src/loops.c`, `pulse_init` / `pulse_wait`, guarded by `__QNX__` |
| High resolution timing on the CPU cycle counter, calibrated from `SYSPAGE_ENTRY(qtime)` | `src/util.c`, `rt_init_clock`, `rt_cycles_to_ns` |
| CPU pinning through `ThreadCtl(_NTO_TCTL_RUNMASK)` | `src/util.c`, `rt_pin_cpu` |
| Resource manager: `dispatch_create`, `resmgr_attach`, `iofunc_*`, `MsgReply`, `/dev/rtlab` | `src/rtlab_rm.c` (entire file) |
| QNX build files (`qcc`, `-Vgcc_ntox86_64`, target variants) | `Makefile` |
| Real-time scheduling and mutex protocols | `src/util.c` `rt_set_realtime`, `src/pilab.c` |

The tool refuses to pretend. On a non-QNX host it prints `platform=devhost`,
writes `platform=devhost` into every CSV, and substitutes a POSIX timer for
the pulse path, so a host run can never be mistaken for a QNX measurement.

## Layout

```text
src/rtlab.c      benchmark driver: schedule, CSV, JSON, CLI
src/loops.c      the five wait strategies
src/stats.c      percentiles, standard deviation, ASCII histogram
src/util.c       clock, scheduling, CPU pinning, load threads
src/pilab.c      priority inheritance experiment
src/rtlab_rm.c   resource manager exposing /dev/rtlab
tools/rtreport.py  CSV to charts and a markdown report (stdlib only)
docs/BUILD.md    QNX SDP 8.0 build and VM steps for Windows and Ubuntu, host toolchain
docs/METHOD.md   exactly what is measured, and what it does not prove
docs/CODELAB.md  a 45 minute tutorial that ends with your own jitter chart
docs/CHECKLIST.md  submission night, in order
tests/qnx_stub/  documented QNX signatures, to type-check the QNX paths on a host
Makefile         QNX cross build
Makefile.host    development build, for contributors without a licence
```

## Design notes

**Why pulses and not signals.** Both modes use a kernel timer, but the wake-up
event differs. `posix` asks the timer to raise a signal, and the thread waits
in `sigwaitinfo()`. `pulse` gives the timer a QNX `SIGEV_PULSE` event aimed at
a channel created with `_NTO_CHF_FIXED_PRIORITY`; the thread waits in
`MsgReceivePulse()`. When the timer fires, the kernel queues a pulse for that
thread, with no signal involved and with the receiving thread's own priority
left unchanged. Both paths are in the benchmark so the difference is measured
side by side instead of asserted.

**Why percentiles.** A mean of 40 us is compatible with one wake-up in a
thousand arriving 8 ms late, and that one wake-up is the one that misses the
deadline. RTLab reports p50, p99, p99.9 and max, plus an overrun count.

**Why the absolute deadline.** Each iteration's deadline is `t0 + k * period`,
not "now + period". Relative waits accumulate every millisecond of work into
the next period, which is exactly what the `naive` mode demonstrates.

## Limitations

- Numbers depend on the hardware, the virtual machine software and what else is running.
  Compare modes measured in the same session, not across machines.
- `spin` burns a core by design; it is a reference line, not a recommendation.
- A virtual machine cannot show the last microsecond of real hardware. Compare
  strategies inside one session; do not read VM tails as hardware limits.
- The priority inheritance experiment needs all threads on one CPU to be
  meaningful, which is why `--cpu 0` is the default.

## License

MIT. See [LICENSE](LICENSE).
