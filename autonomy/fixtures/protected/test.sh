#!/bin/sh










set -e
cd "$(dirname "$0")"

fail=0
check() {
    awk -v v="$2" -v lo="$3" -v hi="$4" 'BEGIN{exit !(v>=lo && v<=hi)}' || {
        echo "FAIL: $1 = $2 outside [$3, $4]"; fail=1; }
}

LOSSY=$(./sisim)
LOSSLESS=$(./sisim lossless)
NEXT=$(./sisim next)

LH=$(echo "$LOSSY"    | sed -n 's/EYE_HEIGHT_MV=//p')
LW=$(echo "$LOSSY"    | sed -n 's/EYE_WIDTH_NS=//p')
UH=$(echo "$LOSSLESS" | sed -n 's/EYE_HEIGHT_MV=//p')
UW=$(echo "$LOSSLESS" | sed -n 's/EYE_WIDTH_NS=//p')
NX=$(echo "$NEXT"     | sed -n 's/NEXT_DB=//p')

echo "lossy:    eye height $LH mV, eye width $LW ns"
echo "lossless: eye height $UH mV, eye width $UW ns"
echo "next:     $NX dB"

check "lossy eye height (mV)"    "$LH" 700 850
check "lossy eye width (ns)"     "$LW" 0.6 2.0
check "lossless eye height (mV)" "$UH" 650 850
check "lossless eye width (ns)"  "$UW" 1.2 2.1
check "NEXT (dB)"                "$NX" -60 -10

awk -v a="$LH" -v b="$UH" 'BEGIN{exit !(a<b)}' || {
    echo "FAIL: lossy eye height $LH not below lossless $UH"; fail=1; }

if [ "$fail" -eq 0 ]; then echo "ALL CHECKS PASSED"; else exit 1; fi

