set -eo pipefail
src=$(cd "$(dirname "$0")" && pwd)
source "$HOME/qnx800/qnxsdp-env.sh" >/dev/null
mkdir -p "$HOME/qnxvm-repro"; cd "$HOME/qnxvm-repro"
qcc -Vgcc_ntox86_64 -Wall -O2 -o repro "$src/timeout_repro.c"
[ -d local ] || mkqnximage --type=qemu --arch=x86_64 --noprompt --build </dev/null >/dev/null
echo "[perms=0755] bin/repro=$PWD/repro" > local/snippets/system_files.custom
printf '/system/bin/repro\nshutdown\n' > local/snippets/post_start.custom
mkqnximage --build </dev/null >build.log 2>&1
timeout 200 qemu-system-x86_64 -enable-kvm -cpu host -smp 2 -m 1G -no-reboot -display none \
  -drive file=output/disk-qemu.vmdk,if=ide,id=drv0 -kernel output/ifs.bin -serial stdio \
  -object rng-random,filename=/dev/urandom,id=rng0 -device virtio-rng-pci,rng=rng0 </dev/null | tr -d "\r" > serial.log || true
grep -E "REPRO|rror|not found" serial.log || tail -15 serial.log
