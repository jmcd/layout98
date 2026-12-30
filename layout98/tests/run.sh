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
