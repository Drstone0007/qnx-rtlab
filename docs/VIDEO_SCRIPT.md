# Demo video: shot list

Target length **2:45**, hard limit 3:00. Judges are not required to watch
beyond three minutes, so the first 30 seconds must contain the whole claim.

Rules that matter for this prize: public YouTube upload, no third-party music
or trademarks you do not own, and the project must visibly be running on QNX.

## Before you record

- Record the terminal at a large font (18 pt or more). Judges watch on phones.
- Close everything else on the host: no notifications, no personal paths, no
  browser tabs with your email in the title bar.
- Run the suite once before recording so the numbers are warm and the files
  already exist. Then record the second run.
- Have these open in tabs: the repo page, `report/jitter-cdf.svg`, the terminal
  on the QNX target.
- No music. If you want sound, a plain voice is better than a track you do not
  own.

## 0:00 - 0:15  The claim

**Shot**: the jitter chart, full screen.

**Voice**: "Every control loop promises to start again in one millisecond.
Most of them quietly break that promise. This is RTLab: five ways to wait for
a deadline, measured on QNX 8.0, so the difference is a number instead of an
opinion."

## 0:15 - 0:35  What it is

**Shot**: the repository tree, then the mode table in the README.

**Voice**: "One binary, one loop, five wait strategies: a QNX kernel pulse, a
POSIX timer, a sleep to an absolute deadline, the naive sleep that drifts, and
a busy wait as the floor. Same driver, same deadlines, same statistics. Only
the wake-up changes."

## 0:35 - 1:10  The run

**Shot**: terminal on the QNX target.

```sh
./rtlab --mode all --period-us 1000 --iterations 20000 --out results
```

**Voice**: "This is running on QNX 8.0 in QEMU, at one kilohertz, twenty
thousand samples each. The number that matters is not the median, it is the
tail: p99, p99.9 and max, plus how many cycles were actually missed."

**Note**: cut the wait. Show the command, then jump to the finished table. A
twenty second pause in a three minute video is a lost judge.

## 1:10 - 1:30  The picture

**Shot**: `report/jitter-cdf.svg`, then `jitter-bars.svg`.

**Voice**: "This is the same data as a distribution. The closer a curve hugs
the left, the tighter the loop. The naive sleep walks off to the right and
never comes back: every period pays for the one before it."

## 1:30 - 1:55  Under load

**Shot**: terminal.

```sh
./rtlab --mode pulse --cpu 0 --hog 3 --iterations 20000 --out results/loaded
```

**Voice**: "Anyone can be on time on an idle machine. Same loop, pinned to one
CPU, with three busy threads competing for it. The tail grows, the schedule
holds, because priority decides who runs, not luck."

## 1:55 - 2:25  The failure that hides

**Shot**: terminal, then `report/pilab.svg`.

```sh
./pilab --attempts 30 --out results
```

**Voice**: "Three threads, one CPU. The low priority thread holds a mutex, a
middle thread burns CPU without touching it, the high priority thread needs the
mutex now. Without inheritance, the high priority thread waits for the middle
one: unbounded, and nothing to do with the lock. With priority inheritance it
waits only for the rest of the critical section. Same code, one attribute
changed, an order of magnitude less blocking."

## 2:25 - 2:40  The service

**Shot**: terminal.

```sh
./rtlab_rm &
echo start > /dev/rtlab
cat /dev/rtlab
echo rate_us=2000 > /dev/rtlab
cat /dev/rtlab
```

**Voice**: "And because a loop in a program is a demo, the same loop is also a
resource manager. It lives behind /dev/rtlab, answers reads with live
percentiles, and never leaves real time to serve a client."

## 2:40 - 2:50  Close

**Shot**: repo page, then the chart again.

**Voice**: "RTLab. Source, build steps and a forty five minute codelab are in
the repository. Measure your own tail before you trust your own loop."

## After recording

- Upload as **public**, not unlisted.
- Title: `RTLab: measuring real-time jitter on QNX 8.0`
- Description: one paragraph, the repo link, and the QNX version and target
  used. Say it is QEMU if it is QEMU.
- Check the video is under 3:00 in the YouTube player before you submit the
  link.
