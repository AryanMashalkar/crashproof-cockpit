#!/bin/sh
# Live side-by-side demo, run at boot by bench-qemu.sh live. Args: BINDIR
# off = no priority inheritance, no HAM.  on = inheritance + HAM restart.
B=$1
ham &
sleep 1
"$B/secpolpush" /proc/boot/secpol.bin || exit 1 # see secpol.txt
"$B/ham_guard" "$B/vehicle_speed -p 10 -n /dev/vehicle/speed_on" || exit 1
"$B/vehicle_speed" -p 10 -f -n /dev/vehicle/speed_off &
sleep 1
for m in off on; do
    "$B/cluster" -l -p 30 -s 21600 -d /dev/vehicle/speed_$m -o /dev/shmem/$m.csv >/dev/null &
done
stty -echo 2>/dev/null # typed commands must not mix into the report lines
"$B/bridge"
