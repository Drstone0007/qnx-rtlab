#!/bin/sh
# Type-check the QNX-only code paths with a host compiler and the stubs in
# tests/qnx_stub. This is a smoke test for typos and missing declarations,
# NOT a QNX build. The real build is `make` with qcc.
#
#   sh tests/qnx_syntax_check.sh [cc]

set -e
CC=${1:-cc}
ROOT=$(dirname "$0")/..
STUB="$ROOT/tests/qnx_stub"

echo "QNX path syntax check with $CC (stub headers, no link)"
for src in rtlab.c loops.c util.c stats.c pilab.c rtlab_rm.c; do
    "$CC" -fsyntax-only -D__QNX__ -std=gnu11 -D_POSIX_C_SOURCE=200809L \
        -D_QNX_SOURCE -D_DEFAULT_SOURCE \
        -Wall -Wextra -Wno-unused-parameter \
        -I"$STUB" -I"$ROOT/src" "$ROOT/src/$src"
    echo "  ok  src/$src"
done
echo "all QNX code paths parse against the documented signatures"
