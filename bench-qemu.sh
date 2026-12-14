#!/usr/bin/env bash
# Build a QNX QEMU image that runs run.sh at boot, capture CSVs from serial, plot. Run in WSL.
# `bench-qemu.sh live [--lan]` instead runs the side-by-side demo at http://localhost:8000;
# --lan also serves a phone attack page. `bench-qemu.sh example` runs examples/sensor.c.
set -eo pipefail
here=$(cd "$(dirname "$0")" && pwd); app="$here"; out="$here/results"
source "$HOME/qnx800/qnxsdp-env.sh" >/dev/null
mkdir -p "$HOME/qnxvm" "$out"; cd "$HOME/qnxvm"
[ -d local ] || mkqnximage --type=qemu --arch=x86_64 --noprompt --build </dev/null >/dev/null
bins="vehicle_speed cluster hog bridge rogue sensor"; [ -x "$app/build/x86_64/ham_guard" ] && bins="$bins ham_guard"
mkdir -p app; for b in $bins; do cp "$app/build/x86_64/$b" app/; done; tr -d "\r" <"$app/run.sh" >app/cc_run.sh  # mkifs rejects spaces in paths
tr -d "\r" <"$app/live.sh" >app/cc_live.sh
tr -d "\r" <"$app/secpol.txt" >app/secpol.txt
"$QNX_HOST/usr/bin/secpolcompile" -o app/secpol.bin app/secpol.txt
echo "secpol.bin=$PWD/app/secpol.bin" >local/snippets/ifs_files.custom  # /proc/boot, where `on -T` looks
{ for b in $bins; do echo "[perms=0755] bin/$b=$PWD/app/$b"; done
  echo "etc/cc_run.sh=$PWD/app/cc_run.sh"
  echo "etc/cc_live.sh=$PWD/app/cc_live.sh"
  echo "[perms=0755] bin/secpolpush=$QNX_TARGET/x86_64/bin/secpolpush"
  # ham goes in bin: the image PATH has no /system/sbin
  if [ -x app/ham_guard ]; then for f in bin/ham=sbin/ham bin/hamctrl=sbin/hamctrl lib/libham.so.2=lib/libham.so.2; do echo "[perms=0755] ${f%=*}=$QNX_TARGET/x86_64/usr/${f#*=}"; done; fi; } > local/snippets/system_files.custom
cat > local/snippets/post_start.custom <<'P'
sh /system/etc/cc_run.sh /system/bin /dev/shmem
for m in off on; do echo "@@BEGIN $m"; cat /dev/shmem/$m.csv; echo "@@END $m"; done
shutdown
P
if [ "$1" = live ]; then : >local/snippets/post_start.custom; fi
if [ "$1" = example ]; then printf '/system/bin/sensor\nshutdown\n' >local/snippets/post_start.custom; fi
mkqnximage --build </dev/null >"$out/build-image.log" 2>&1
qemu=(qemu-system-x86_64 -enable-kvm -cpu host -smp 2 -m 1G -no-reboot -display none \
  -drive file=output/disk-qemu.vmdk,if=ide,id=drv0 -kernel output/ifs.bin -serial stdio \
  -object rng-random,filename=/dev/urandom,id=rng0 -device virtio-rng-pci,rng=rng0)
if [ "$1" = live ]; then exec python3 "$app/live.py" ${2:+"$2"} -- "${qemu[@]}"; fi
if [ "$1" = example ]; then
  timeout 300 "${qemu[@]}" </dev/null | tr -d '\r' | grep "served at"; exit
fi
timeout 300 "${qemu[@]}" \
  </dev/null | tr -d '\r' >"$out/serial.log" || true
for m in off on; do sed -n "/^@@BEGIN $m\$/,/^@@END $m\$/{/^@@/!p}" "$out/serial.log" >"$out/$m.csv"; done
python3 "$app/plot.py" "$out/off.csv" "$out/on.csv" "$out/lateness.svg"
