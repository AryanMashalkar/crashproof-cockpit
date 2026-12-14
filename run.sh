#!/bin/sh
# Off/on experiment. Run as root on the QNX target: sh run.sh BINDIR [OUTDIR]
# Timeline per mode: hog from 5 s to 15 s, service killed at 20 s, end at 30 s.
# off = no priority inheritance, no HAM.  on = inheritance + HAM restart.
# STATUS: runs on QNX SDP 8.0 (QEMU x86_64).
B=$(cd "${1:?usage: sh run.sh BINDIR [OUTDIR]}" && pwd) || exit 1
O=${2:-/tmp}

run() {
    F=-f; if [ "$1" = on ]; then F=; fi
    [ -x "$B/ham_guard" ] || echo "NOTE: no ham_guard, mode $1 has no HAM restart"
    if [ "$1" = on ] && [ -x "$B/ham_guard" ]; then
        ham &
        sleep 1
        "$B/ham_guard" "$B/vehicle_speed -p 10" || exit 1
    else
        "$B/vehicle_speed" -p 10 $F &
    fi
    sleep 1
    "$B/cluster" -p 30 -s 30 -o "$O/$1.csv" >"$O/$1.gauge" &  # console output stalls under the hog and skews timing
    cl=$!
    sleep 5
    "$B/hog" -p 20 -s 10 &
    sleep 15
    slay -f -s KILL vehicle_speed
    wait $cl
    if [ "$1" = on ] && [ -x "$B/ham_guard" ]; then hamctrl -stop; fi
    slay -f vehicle_speed
    sleep 1
}

run off
run on
echo "wrote $O/off.csv $O/on.csv"
