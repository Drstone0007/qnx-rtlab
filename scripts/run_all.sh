#!/bin/sh
# Runs the full RTLab suite on a QNX target and leaves everything in one place.
#
#   ./scripts/run_all.sh [output-dir]
#
# Copy the binaries next to this script first (make deploy, or scp), then:
#   chmod +x scripts/run_all.sh
#   ./scripts/run_all.sh results

set -e

OUT=${1:-results}
BIN=$(dirname "$0")/..

echo "RTLab full run -> $OUT"
mkdir -p "$OUT"

echo "[1/4] all five strategies, 1 kHz, 20000 samples each"
"$BIN/rtlab" --mode all --period-us 1000 --iterations 20000 --quiet --out "$OUT"

echo "[2/4] same loop under load, one CPU, three busy threads"
"$BIN/rtlab" --mode pulse --cpu 0 --hog 3 --iterations 20000 --quiet --out "$OUT/loaded"

echo "[3/4] priority inheritance experiment"
"$BIN/pilab" --attempts 30 --out "$OUT"

echo "[4/4] done"
echo
echo "Files:"
ls -1 "$OUT"
echo
echo "Copy the folder back to the host and run:"
echo "  python3 tools/rtreport.py $OUT --out report"
