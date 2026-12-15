# Codelab: your first measured real-time loop on QNX 8.0

45 minutes, one terminal, no hardware beyond the machine you already have.
You finish with a chart of your own wake-up times and a number you can defend.

This is the tutorial entry for the Best Codelab / Tutorial prize. It assumes
you can install QNX SDP 8.0 (see [BUILD.md](BUILD.md) if not) and nothing
else. Every command is copy-pasteable; every checkpoint tells you what you
should see before moving on.

---

## Step 0: the idea, in 30 seconds

A control loop must start every period, at the same distance every time. If
the period is 1 ms and the loop starts at 1.4 ms three times a second, the
robot twitches. The distance between "when it should have started" and "when
it did start" is called **lateness**. This codelab makes lateness visible,
then reduces it.

## Step 1: build the tool (5 min)

```sh
source ~/qnx800/qnxsdp-env.sh     # Windows: C:\qnx800\qnxsdp-env.bat
git clone <your-fork-url> rtlab
cd rtlab
make
./build/gcc_ntox86_64/rtlab --help
```

**Checkpoint**: `--help` prints five modes: `pulse`, `posix`, `sleep`, `naive`,
`spin`.

If you have no QNX target yet, build the development version and read the
numbers as a shape, not as a result:

```sh
make -f Makefile.host
./build/host/rtlab --mode all --iterations 2000
```

## Step 2: the naive loop (5 min)

Every real-time bug starts here:

```sh
./rtlab --mode naive --period-us 1000 --iterations 5000 --quiet
```

**Checkpoint**: `overrun` climbs towards the iteration count, and lateness keeps
growing instead of settling. Nothing is broken; the loop is sleeping 1 ms *on
top of* the time it spends working, so every period starts a little later than
the one before.

Open `results/naive.csv` and plot lateness against `iter` in your head: it is
a straight line going up. That line is the bug.

## Step 3: absolute deadlines (5 min)

The fix is not a better sleep, it is a schedule:

```sh
./rtlab --mode sleep --period-us 1000 --iterations 5000 --quiet
```

**Checkpoint**: lateness stops growing. It now sits at the wake-up cost of the
sleep timer, and the overrun count drops to zero or near it. The loop is now
correct in principle; it is only imprecise.

## Step 4: the real-time wake-up (10 min)

Now change how the thread is woken, not when:

```sh
./rtlab --mode pulse --period-us 1000 --iterations 20000 --out results
```

**Checkpoint**: `pulse` should beat `sleep` and `posix` on p99, and the gap
should be biggest in the tail, not in the median.

Why: `TimerTimeout()` arms a kernel timer directly on the thread's blocking
receive, and `MsgReceivePulse()` returns from the kernel with the thread
already at its own priority. There is no signal handler, no user space
round trip, and no priority change on the way back in. On QNX this is the
documented pattern for periodic real-time work, and it is why the mode exists.

## Step 5: put it under load (5 min)

A quiet system flatters everyone. Pin the loop to one CPU and add three busy
threads below it:

```sh
./rtlab --mode pulse --cpu 0 --hog 3 --iterations 20000 --out results/loaded
```

**Checkpoint**: p99 grows, but the schedule holds. The load threads never run
while the real-time thread is runnable, because priorities, not luck, decide.

Then do the wrong thing on purpose:

```sh
./rtlab --mode sleep --cpu 0 --hog 3 --iterations 20000 --out results/loaded
```

The comparison of those two files is the whole lesson of the codelab.

## Step 6: the failure mode that hides (5 min)

```sh
./pilab --attempts 30 --out results
```

**Checkpoint**: the `none` row is several times the `inherit` row. On a
development host the same experiment reads:

```text
none     HIGH blocked: p50 11.14 ms
inherit  HIGH blocked: p50  1.78 ms
```

Your figures will differ, the ratio should not.

Three threads, one CPU: LOW holds a mutex, MED burns CPU without touching the
mutex, HIGH needs the mutex. Without inheritance, HIGH waits for MED, which is
unbounded and unrelated to the critical section. With `PTHREAD_PRIO_INHERIT`,
LOW borrows HIGH's priority, MED cannot preempt it, and HIGH waits only for
the rest of the section.

If you take one thing away: **a mutex protocol is a real-time decision**, and
the default is the wrong one for a control loop.

## Step 7: make it a picture (5 min)

```sh
python3 tools/rtreport.py results --out report
```

Open `report/report.md` and the three SVGs. You now have:

- the distribution of your own wake-up lateness,
- a p50/p99/p99.9/max comparison of five strategies,
- the priority inversion chart.

**Checkpoint**: every chart says `platform: qnx`. If it says `devhost`, you
measured your laptop, not QNX.

## Step 8: the service version (5 min)

A loop in a program is a demo. A loop behind a path is a product:

```sh
./rtlab_rm &
echo start > /dev/rtlab
cat /dev/rtlab
echo rate_us=2000 > /dev/rtlab
cat /dev/rtlab
echo stop > /dev/rtlab
```

**Checkpoint**: the period line changes, `samples` keeps climbing while
running, and reading the file never disturbs the loop. That separation, a
dispatch thread for clients and a real-time thread for the work, is the
pattern you will reuse in every QNX project you build after this one.

---

## Where to go next

- Change `--work-us` to 300 and see how much of the period the work eats
  before the tail starts to matter.
- Run with `--period-us 500` and find the point where the `sleep` mode starts
  to overrun while `pulse` still holds.
- Add a sixth mode to `src/loops.c`. The interface is three functions; if you
  can describe a wait, you can measure it.
- Port the experiment to a Raspberry Pi 5 and compare against QEMU. Same
  code, same flags, different numbers. That difference is the cost of
  emulation, and it is worth seeing once.
