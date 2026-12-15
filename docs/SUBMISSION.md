# Devpost submission text

Draft, not yet submitted. Real QNX build and run evidence is included below.
Only the external demo-video link remains before this text is ready to paste.

---

## Project name

RTLab

## Elevator pitch (tagline, 200 characters max)

Five ways to wait for a deadline on QNX 8.0. A jitter lab that shows why your
control loop misses its period, wrapped in a resource manager so the
measurement itself can be a service.

## Category

Robotics & Medical

## Built with

QNX 8.0 (QNX SDP 8.0, QNX Everywhere), C11, `qcc`, a generated x86_64 QNX virtual machine, POSIX threads,
Python 3 standard library

---

## Inspiration

Every robotics and medical control loop is a promise: *I will start again in
one millisecond*. Most of the code that breaks that promise looks perfectly
reasonable. `sleep(period)` reads like a schedule and behaves like a debt
collector. A mutex looks like a lock and is actually a priority trap. We
wanted a tool that makes those two failures visible in a chart, on the OS that
is famous for getting timing right, so a team can see the difference before a
device ships instead of after.

## What it does

RTLab runs the same periodic control loop five different ways and records
every wake-up on the CPU cycle counter. On QNX 8.0 the five wait strategies
are:

- `pulse` creates a kernel timer whose expiry event is a QNX pulse aimed at
  the thread's own channel, arms it for each absolute deadline, then blocks in
  `MsgReceivePulse()`. The pulse lands the thread straight into the receive,
  at its own priority, with no signal handler involved.
- `posix` arms a POSIX timer with `SIGEV_SIGNAL` and blocks in `sigwaitinfo()`.
- `sleep` sleeps onto an absolute deadline.
- `naive` sleeps one period at a time, the way most first attempts do, and
  drifts.
- `spin` busy-waits on `ClockCycles()` as the latency floor.

For each mode it reports p50, p99, p99.9 and max lateness plus an overrun
count, writes every sample to CSV, and builds charts from that CSV with a
dependency-free Python tool.

Headline from our QNX run on VirtualBox x86_64: at 1 kHz, pulse timing measured
p50 1.17 ms, p99 43.61 ms, p99.9 49.99 ms and max 51.65 ms over 2,000 samples,
with 1,105 overruns.

It also ships two things a benchmark usually does not:

1. **A resource manager.** `rtlab_rm` attaches `/dev/rtlab`, runs the control
   loop on its own real-time thread, and answers `read()` with live
   statistics. `echo start`, `echo stop` and `echo rate_us=2000` control it.
   Client handlers run on the dispatch thread, never on the control thread.
2. **A priority inversion experiment.** `pilab` runs three threads on one CPU:
   LOW holds a mutex, MED burns CPU and never touches it, HIGH needs it now.
   With the default protocol HIGH waits for MED, which is unbounded. With
   `PTHREAD_PRIO_INHERIT`, LOW inherits HIGH's priority and HIGH waits only
   for the rest of the critical section.

## How we built it

The benchmark driver is one loop that hands absolute deadlines
(`t0 + k * period`) to a pluggable wait strategy, so the driver, the CSV
writer and the statistics are identical across modes and only the wake-up
mechanism changes. Timing comes from `clock_gettime(CLOCK_MONOTONIC)` for
deadlines and from `ClockCycles()` scaled by
`SYSPAGE_ENTRY(qtime)->cycles_per_sec` for intervals and work time, which is
what makes sub-microsecond differences visible. The property that matters
most is the thread's own priority: the tool switches to `SCHED_FIFO` and says
so loudly if the system refuses.

The resource manager is a standard QNX dispatch loop, `resmgr_attach`,
`iofunc_*` defaults and two custom handlers, with the control loop isolated
in a second thread.

## Challenges

- **Measuring the schedule, not the sleep.** A loop that sleeps for one period
  measures its own work time, not the schedule it promised. Every mode in the
  main comparison waits for an absolute deadline, `t0 + k * period`; the
  `naive` mode deliberately sleeps relatively so the drift is visible instead
  of hidden.
- **Making the pulse a real pulse.** The first QNX timer draft put a receive
  timeout on `MsgReceivePulse()` instead of giving the timer a pulse event;
  the wait would have ended in `ETIMEDOUT`, not with a delivered pulse. The
  final path creates the timer with `SIGEV_PULSE_INIT` aimed at the thread's
  channel and waits for that pulse. CPU affinity had a related trap on QNX:
  child threads do not inherit a runmask set by `ThreadCtl`, so each load
  thread now pins itself to the requested CPU.
- **A priority experiment that proved nothing.** With three threads floating
  across cores, inversion never appears: they simply run in parallel. Pinning
  all three to one CPU is what makes the experiment meaningful, so `pilab`
  pins them to CPU 0 by default.
- **Keeping host numbers out of the report.** Every non-QNX build stamps
  `platform=devhost` into its output, and the README's only example numbers
  are labelled as a development host check. A laptop number presented as a
  QNX number would be worse than no number at all.

## Accomplishments we are proud of

- One number with a physical meaning: overruns, meaning control cycles
  actually missed.
- The full ladder from naive sleep to kernel pulse in one binary, so every
  strategy runs in the same session against the same driver and statistics.
- A mutex experiment that turns priority inversion into measured results:
  on QNX 8.0, inheritance reduced the p99 blocked wait from 12.75 ms to
  0.21 ms in a 30-attempt run.
- A measurement service that lives behind `/dev/rtlab`.
- Zero dependencies in the reporting tool: Python standard library and SVG.

## What we learned

A control loop is judged by its worst wake-up, not its average one. The gap
between "portable" and "real-time" lives in the tail: medians can sit close
together while the worst wake-ups and overrun counts tell a different story.
RTLab exists to put both in front of a team on its own target, with raw samples
beside every chart. Real-time engineering is the discipline of looking at the
tail and refusing to average it away.

## What's next

- A hardware target (Raspberry Pi 5) run next to the virtual machine run, to quantify the
  cost of emulation.
- A trace mode that records which interrupt or thread caused each outlier
  spike.
- A `devctl` interface so a supervisor can read percentiles without parsing
  text.

---

## Evidence of QNX use (paste this section too)

| what | where |
|---|---|
| QNX-only wake-up path | `src/loops.c`, `pulse_init` / `pulse_wait`, `ChannelCreate` + `SIGEV_PULSE_INIT` + `timer_create` + `MsgReceivePulse` |
| Cycle counter calibrated from the QNX system page | `src/util.c`, `rt_init_clock`, `rt_cycles_to_ns` |
| CPU pinning with `ThreadCtl(_NTO_TCTL_RUNMASK)` | `src/util.c`, `rt_pin_cpu`; each thread pins itself because QNX does not inherit the runmask |
| Resource manager (`/dev/rtlab`) | `src/rtlab_rm.c`, `dispatch_create`, `resmgr_attach`, `iofunc_func_init` |
| QNX build files and target selection | `Makefile` (`qcc -Vgcc_ntox86_64`, `gcc_ntoaarch64le`) |
| Real-time scheduling and mutex protocols | `src/util.c` `rt_set_realtime`, `src/pilab.c` |

Demonstration: the video shows `rtlab` and `pilab` running on QNX 8.0 on a
generated x86_64 virtual machine, with the CSV files produced on the target and
the charts built from those files.

## Build and run instructions (short form)

```sh
source ~/qnx800/qnxsdp-env.sh      # Windows: C:\qnx800\qnxsdp-env.bat
make                                # qcc, x86_64
scp build/gcc_ntox86_64/rtlab qnxuser@<target>:/data/home/qnxuser/
./rtlab --mode all --period-us 1000 --iterations 20000 --out results
python3 tools/rtreport.py results --out report
```

Full version, including generating a virtual machine target with
`mkqnximage` on a supported host, is in `docs/BUILD.md`.

## Links

- Public repository: <https://github.com/Drstone0007/qnx-rtlab>
- Demo video (YouTube, public, under 3 minutes): not recorded yet
- Codelab: <https://github.com/Drstone0007/qnx-rtlab/blob/main/docs/CODELAB.md>
- QNX version used: QNX SDP 8.0
- Target: Oracle VirtualBox x86_64 generated QNX VM
