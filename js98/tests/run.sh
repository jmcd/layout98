#!/bin/sh
# usage: tests/run.sh path/to/js [update|gcstress]
# Compares each test's output with its .out file; dates run in several zones.
js=$(realpath "$1"); cd "$(dirname "$0")" || exit 1; dir=.; fail=0
export ASAN_OPTIONS=detect_leaks=0
check() { # name tz script
    out=$dir/$1.out
    if [ "$update" ]; then TZ=$2 "$js" -v 130 "$(basename "$3")" >"$out" 2>&1; return; fi
    if TZ=$2 "$js" -v 130 "$(basename "$3")" 2>&1 | diff -u "$out" -; then echo "ok   $1"
    else echo "FAIL $1"; fail=1; fi
}
update=
[ "$2" = update ] && update=1
# 200,000 allocations with a full collection each would take far too long
[ "$2" = gcstress ] || check language UTC "$dir/language.js"
check quirks UTC "$dir/quirks.js"
check library UTC "$dir/library.js"
check recover UTC "$dir/recover.js"
for z in Europe/London America/Los_Angeles Asia/Kolkata Australia/Sydney; do
    check "dates-$(basename $z)" $z "$dir/dates.js"
done
exit $fail
