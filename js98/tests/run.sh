#!/bin/sh
# The contents of this file are subject to the Netscape Public License
# Version 1.0 (the "License"); you may not use this file except in
# compliance with the License. You may obtain a copy of the License at
# http://www.mozilla.org/NPL/
#
# Software distributed under the License is distributed on an "AS IS"
# basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the
# License for the specific language governing rights and limitations
# under the License.
#
# The Original Code is Mozilla Communicator client code, released March
# 31, 1998.
#
# The Initial Developer of the Original Code is Netscape Communications
# Corporation. Portions created by Netscape are Copyright (C) 1998
# Netscape Communications Corporation. All Rights Reserved.
#
# Contributor(s): jmcd.

# usage: tests/run.sh path/to/js [update|CONFIG]
# Compares each test's output with its .out file; dates run in several zones.
js=$(realpath "$1"); cd "$(dirname "$0")" || exit 1; dir=.; fail=0
export ASAN_OPTIONS=detect_leaks=0
check() { # name tz script
    out=$dir/$1.out
    want=$out
    case $config in wasm*) want=$(mktemp); zones <"$out" >"$want";; esac
    if [ "$update" ]; then TZ=$2 "$js" -v 130 "$(basename "$3")" >"$out" 2>&1; return; fi
    if TZ=$2 "$js" -v 130 "$(basename "$3")" 2>&1 | zones | diff -u "$want" -; then echo "ok   $1"
    else echo "FAIL $1"; fail=1; fi
}
# Emscripten knows a zone's offset but not its name.
zones() { case $config in wasm*) sed 's/ (\(UTC[-+][0-9]*\|[A-Z]*\))//';; *) cat;; esac; }
config=$2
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
