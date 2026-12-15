# Building and running RTLab on QNX 8.0

Everything here was written against the QNX SDP 8.0 documentation. Where a
step depends on something only the licence holder can do (signing in,
accepting the licence), it says so instead of guessing.

Targets covered: **QEMU (recommended, no hardware)** and **Raspberry Pi 5**.
Host covered: **Windows**, with the Linux/macOS differences called out.

```ascii
  Windows host                                QNX 8.0 target
  -------------                               --------------
  QNX SDP 8.0 (qcc, mkqnximage)   --scp-->    /data/home/qnxuser/rtlab
        |                                            |
        |  generates and boots                        |  runs the loop, writes
        v                                            v  results/*.csv
  QEMU x86_64 image  <----------- results ----------  (scp back)
        |
        v
  python tools/rtreport.py  ->  report/*.svg + report.md
```

## 1. Get the QNX Everywhere licence

The licence is free for non-commercial use but it is tied to your myQNX
account, so this part has to be done by you:

1. Create a myQNX account. The "create a myQNX account" link on the QNX
   Everywhere page below opens the myQNX sign-in page, where the registration
   form sits behind the account prompt.
2. Open <https://qnx.software/en/developers/get-started/qnx-everywhere> and
   complete the QNX Everywhere licence form while signed in.
3. When the licence arrives, open the myQNX License Manager and **deploy the
   licence to your own account**. Installing the SDP without this step fails
   at the end, after the multi gigabyte download, which is a sad way to spend
   an evening.
4. Install **QNX Software Center**, sign in, and install **QNX SDP 8.0**
   including the x86_64 target. The official walkthrough is the
   [QNX SDP 8.0 Quickstart](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.qnxsdp.quickstart/topic/install_host.html).

Check it worked: `C:\qnx800\qnxsdp-env.bat` should exist.

## 2. Open the SDP environment

```bat
C:\qnx800\qnxsdp-env.bat
```

That sets `QNX_HOST`, `QNX_TARGET` and puts `qcc`, `mkqnximage` and friends on
`PATH`. Every command below needs it. Linux/macOS hosts use
`source ~/qnx800/qnxsdp-env.sh`.

## 3. Build RTLab

```bat
cd qnx-rtlab
make
```

Binaries land in `build\gcc_ntox86_64\`: `rtlab`, `pilab`, `rtlab_rm` (if your
SDP build appends `.exe` to target binaries, keep the `.exe` in the `scp`
commands below). For a Pi 5 (64-bit ARM):

```bat
make TARGET=gcc_ntoaarch64le
```

`make` uses `qcc` with `-Vgcc_ntox86_64`. If you see "qcc not found", the
environment script from step 2 is not active in this shell.

## 4. Create a QEMU target

QNX generates its own VM image, so there is no separate QNX download:

```bat
mkdir C:\qnx-vm
cd C:\qnx-vm
mkqnximage --type=qemu --build --run --getip
```

- `--build` builds the image, `--run` boots it, `--getip` waits until it is up
  and prints its address, for example `192.168.1.77`.
- If you prefer a windowless VM: `mkqnximage --type=qemu --build --run=-h --getip`.
  Console output then goes to `output\qemu.out`.
- Images made by `mkqnximage` contain the users `root`, `qnxuser` and
  `user1`..`user6`. **The password equals the username** (so `qnxuser` /
  `qnxuser`). These credentials are for the throwaway VM only; the generated
  image is not a hardened system and the docs say so.
- Stop the VM with `mkqnximage --stop`, wipe it with `--wipe`.
- QEMU itself must be on `PATH`. If `mkqnximage` complains, install QEMU for
  Windows (<https://www.qemu.org/download/#windows>) and open a new shell.

## 5. Deploy and run

```bat
cd qnx-rtlab
set TARGET_IP=192.168.1.77
scp build\gcc_ntox86_64\rtlab build\gcc_ntox86_64\pilab build\gcc_ntox86_64\rtlab_rm qnxuser@%TARGET_IP%:/data/home/qnxuser/
scp -r scripts qnxuser@%TARGET_IP%:/data/home/qnxuser/
ssh qnxuser@%TARGET_IP%
```

On the target:

```sh
cd /data/home/qnxuser
chmod +x rtlab pilab rtlab_rm scripts/run_all.sh

# one command for the whole suite (about two minutes), or run the four below by hand
./scripts/run_all.sh results

# the main experiment: all five strategies, 1 kHz, 20 000 samples each
./rtlab --mode all --period-us 1000 --iterations 20000 --out results

# the same loop under load, pinned to one CPU with three busy threads below it
./rtlab --mode pulse --cpu 0 --hog 3 --iterations 20000 --out results/loaded

# priority inheritance, both protocols
./pilab --attempts 30 --out results

# the resource manager
./rtlab_rm &
echo start > /dev/rtlab
cat /dev/rtlab
echo stop > /dev/rtlab
```

If `rtlab` warns that it could not switch to `SCHED_FIFO`, the security policy
is restricting priorities. Log in as `root` on the VM image and run it again;
the numbers only mean something when the thread is actually real-time.

A full `--mode all` run at 1 kHz with 20 000 samples takes about two minutes,
most of it in `naive`, which by design drifts far behind its schedule.

## 6. Collect the results and build the report

```bat
scp -r qnxuser@%TARGET_IP%:/data/home/qnxuser/results .
python tools\rtreport.py results --out report
```

`report\report.md` plus `report\jitter-cdf.svg`, `report\jitter-bars.svg` and
`report\pilab.svg`. Open the SVGs in any browser. If the report starts with a
warning that the platform is `devhost`, you are looking at host numbers, not
QNX numbers.

## 7. Raspberry Pi 5 instead of QEMU

Same code, different target and toolchain:

```bat
make TARGET=gcc_ntoaarch64le
scp build\gcc_ntoaarch64le\rtlab qnxuser@<pi-ip>:/data/home/qnxuser/
```

You need a QNX BSP for the Pi 5 board and its boot image on an SD card; see
the QNX BSP documentation for your board revision. A Pi gives the most
convincing demo video because the timing is real hardware, not emulated. If
the board image is not ready, QEMU is enough for the submission: it is a
supported target in the hackathon rules.

## 8. Build without a licence (contributors only)

`Makefile.host` compiles the same sources with a normal host compiler so the
statistics, the CSV format and the reporting tool can be tested:

```sh
make -f Makefile.host
./build/host/rtlab --mode all --iterations 2000 --out build/host/results
./build/host/pilab --attempts 20 --out build/host/results
python3 tools/rtreport.py build/host/results --out build/host/report
```

`pulse` falls back to a POSIX timer, `rtlab_rm` refuses to build, and every CSV
is stamped `platform=devhost`. This path exists for development; it is never
the source of a published number.

## Troubleshooting

| symptom | cause | fix |
|---|---|---|
| `qcc: command not found` | SDP environment not sourced | run `qnxsdp-env.bat` in this shell |
| `mkqnximage` fails at `mkifs` | QEMU not installed, or a bad `local/options` | install QEMU, then `mkqnximage --type=qemu --clean --build` |
| `scp` asks for a password and rejects it | user is `qnxuser`, password is `qnxuser` | or log in as `root` / `root` |
| `rtlab` reports huge lateness everywhere | not real-time: SCHED_FIFO refused, or the VM is starved | run as root, close other work on the host, raise QEMU CPU count |
| `/dev/rtlab: No such file or directory` | `rtlab_rm` is not running | start it, it attaches the path at startup |
| `cat /dev/rtlab` shows `state: stopped` | the loop is armed with `echo start` | `echo start > /dev/rtlab` |
