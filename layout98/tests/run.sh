#!/bin/sh
# usage: tests/run.sh build/debug [update]
# Compares each page's boxes with its .out file and its drawing with its .png.
cd "$(dirname "$0")/.." || exit 1
export ASAN_OPTIONS="detect_leaks=0:$ASAN_OPTIONS"
unset LAYOUT98_FONTS
bad=0
new=$1/tests
mkdir -p "$new" || exit 1
for t in tests/*.html; do
    n=$(basename "$t" .html)
    ok=ok
    "$1/boxes" "$t" > "$new/$n.out" 2>&1 || ok="FAIL (boxes)"
    # What it says is in the .out file already.
    "$1/render" "$t" "$new/$n.png" 2> "$new/$n.err" || ok="FAIL (render; see $new/$n.err)"
    if [ "$ok" = ok ] && [ "$2" = update ]; then
	cp "$new/$n.out" "$new/$n.png" tests/
    fi
    for x in out png; do
	[ "$ok" != ok ] || cmp -s "$new/$n.$x" "tests/$n.$x" || ok="FAIL (see $new/$n.$x)"
    done
    [ "$ok" = ok ] || bad=1
    echo "$ok $t"
done
exit $bad
