# Devpost submission text

Copy-paste ready. Anything in `[square brackets]` is a number or link only you
can fill in, because it comes from your own QNX run. Nothing in this file
should be pasted with the brackets still in it.

---

## Project name

RTLab

## Elevator pitch (tagline, 200 characters max)

Five ways to wait for a deadline, measured on QNX 8.0. A jitter lab that shows
why your control loop misses its period, wrapped in a resource manager so the
measurement itself can be a service.

## Category

Robotics & Medical

## Built with

QNX 8.0 (QNX SDP 8.0, QNX Everywhere), C11, `qcc`, QEMU x86_64, POSIX threads,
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

RTLab runs the same periodic control loop five different ways on QNX 8.0 and
records every wake-up on the CPU cycle counter:

- `pulse` arms a kernel timer with `TimerTimeout()` and blocks in
  `MsgReceivePulse()` on a channel. The kernel wakes the thread straight into
  the receive, at its own priority.
- `posix` uses a POSIX timer and `sigwaitinfo()`.
- `sleep` sleeps onto an absolute deadline.
- `naive` sleeps one period at a time, the way most first attempts do, and
  drifts.
- `spin` busy-waits on `ClockCycles()` as the latency floor.

For each mode it reports p50, p99, p99.9 and max lateness plus an overrun
count, writes every sample to CSV, and builds charts from that CSV with a
dependency-free Python tool.

It also ships two things a benchmark usually does not:

1. **A resource manager.** `rtlab_rm` attaches `/dev/rtlab`, runs the control
   loop in its own real-time thread, and answers `read()` with live
   statistics. `echo start`, `echo stop` and `echo rate_us=2000` control it.
   Clients cannot perturb the period because they never share the thread.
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
what makes sub-microsecond differences visible. The condition variable that
matters most is the thread's own priority: the tool switches to `SCHED_FIFO`
and says so loudly if the system refuses.

The resource manager is a standard QNX dispatch loop, `resmgr_attach`,
`iofunc_*` defaults and two custom handlers, with the control loop isolated
in a second thread.

## Challenges

- **Honest measurement.** The first version slept `period` at a time and
  reported tiny numbers, because it measured the sleep and not the schedule.
  Switching to absolute deadlines made the drift obvious and made the
  comparison fair.
- **A priority experiment that proved nothing.** With three threads floating
  across four cores, inversion never appeared: the threads simply ran in
  parallel. Pinning all three to one CPU is what makes the experiment real.
  The `--cpu` flag exists because of that afternoon.
- **Keeping the tool from lying.** Every non-QNX build stamps
  `platform=devhost` into its output, because a laptop number presented as a
  QNX number would be worse than no number at all.

## Accomplishments we are proud of

- One number with a physical meaning: overruns, i.e. control cycles actually
  missed.
- The full ladder from naive to kernel pulse in one binary, measured in the
  same session so the comparison holds.
- Priority inversion demonstrated in a chart, not asserted in a paragraph.
- A measurement service that lives behind `/dev/rtlab`, the QNX way.
- Zero dependencies in the reporting tool: Python standard library and SVG.

## What we learned

The gap between "portable" and "real-time" is entirely in the tail. Medians
barely move between strategies; p99 and max move by an order of magnitude.
Real-time engineering is the discipline of looking at the tail and refusing to
average it away.

## What's next

- A hardware target (Raspberry Pi 5) run next to the QEMU run, to quantify the
  cost of emulation.
- A trace mode that records which interrupt or thread caused each outlier
  spike.
- A `devctl` interface so a supervisor can read percentiles without parsing
  text.

---

## Evidence of QNX use (paste this section too)

| what | where |
|---|---|
| QNX-only wake-up path | `src/loops.c`, `pulse_init` / `pulse_wait`, `TimerTimeout` + `MsgReceivePulse` + `ChannelCreate` |
| Cycle counter calibrated from the QNX system page | `src/util.c`, `rt_init_clock`, `rt_cycles_to_ns` |
| CPU pinning with `ThreadCtl(_NTO_TCTL_RUNMASK)` | `src/util.c`, `rt_pin_cpu` |
| Resource manager (`/dev/rtlab`) | `src/rtlab_rm.c`, `dispatch_create`, `resmgr_attach`, `iofunc_func_init` |
| QNX build files and target selection | `Makefile` (`qcc -Vgcc_ntox86_64`, `gcc_ntoaarch64le`) |
| Real-time scheduling and mutex protocols | `src/util.c` `rt_set_realtime`, `src/pilab.c` |

Demonstration: the video shows `rtlab` and `pilab` running on QNX 8.0 in QEMU,
with the CSV files produced on the target and the charts built from those
files.

## Build and run instructions (short form)

```sh
source ~/qnx800/qnxsdp-env.sh      # Windows: C:\qnx800\qnxsdp-env.bat
make                                # qcc, x86_64
scp build/gcc_ntox86_64/rtlab qnxuser@<target>:/data/home/qnxuser/
./rtlab --mode all --period-us 1000 --iterations 20000 --out results
python3 tools/rtreport.py results --out report
```

Full version, including generating a QEMU target with
`mkqnximage --type=qemu`, is in `docs/BUILD.md`.

## Links to fill in

- Public repository: `[repo url]`
- Demo video (YouTube, public, under 3 minutes): `[video url]`
- Codelab (Best Codelab / Tutorial entry): `[codelab url or repo path docs/CODELAB.md]`
- QNX version used: `[QNX SDP 8.0 build number]`
- Target: `[QEMU x86_64 / Raspberry Pi 5]`
