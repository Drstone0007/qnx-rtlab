# tests/qnx_stub

Not QNX headers. Never installed, never linked, never shipped to a target.

## What it is for

The QNX-only parts of RTLab (`src/loops.c` pulse path, `src/rtlab_rm.c`, the
`__QNX__` branches in `src/util.c`) can only be built with the QNX SDP. That
leaves a window where a typo sits unnoticed until someone with a licence runs
`make`. This directory shrinks that window: a handful of stub headers with the
QNX 8.0 function signatures from the C Library Reference, enough to type-check
the QNX code paths with an ordinary host compiler.

```sh
sh tests/qnx_syntax_check.sh
```

or `make -f Makefile.host qnx-syntax`.

## What it proves, and what it does not

- **Proves**: the QNX sources parse, every identifier is declared, includes are
  complete, argument counts and types match the documented signatures as
  transcribed here, and `-Wall -Wextra` stays quiet.
- **Does not prove**: that QNX headers agree with these stubs in every detail,
  that the link succeeds against QNX libraries, or anything about runtime
  behaviour. The authoritative check is still `make` with `qcc` on a machine
  with the SDP installed.

If the real build ever disagrees with a stub, the real header wins and the
stub gets fixed.
