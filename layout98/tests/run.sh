#!/bin/sh
# usage: tests/run.sh path/to/boxes [update]
cd "$(dirname "$0")/.." || exit 1
export ASAN_OPTIONS="detect_leaks=0:$ASAN_OPTIONS"
bad=0
for t in tests/*.html; do
    out=${t%.html}.out
    if [ "$2" = update ]; then "$1" "$t" > "$out" || bad=1; continue; fi
    if "$1" "$t" 2>&1 | cmp -s - "$out"; then echo "ok   $t"; else echo "FAIL $t"; bad=1; fi
done
exit $bad
