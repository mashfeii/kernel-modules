#!/bin/sh
# Build int_stack.ko and kernel_stack, drop them into ~/lab3/rootfs/,
# rebuild rootfs.ext2 and sd.img so the next ./run-qemu.sh boots a
# rootfs that already contains the module.
#

set -eu

cd "$(dirname "$0")/.."
LAB3="${LAB3:-$HOME/lab3}"

[ -d "$LAB3" ] || { echo "missing: $LAB3 (set LAB3=...)" >&2; exit 1; }
[ -f "$LAB3/scripts/build-sd.sh" ] || { echo "missing: $LAB3/scripts/build-sd.sh" >&2; exit 1; }

echo "==> building int_stack.ko"
make -C int_stack

echo "==> building kernel_stack"
make -C kernel_stack

echo "==> installing into rootfs"
mkdir -p "$LAB3/rootfs/root" "$LAB3/rootfs/usr/local/bin"
install -m 0644 int_stack/int_stack.ko          "$LAB3/rootfs/root/int_stack.ko"
install -m 0755 kernel_stack/kernel_stack       "$LAB3/rootfs/usr/local/bin/kernel_stack"

install -m 0755 scripts/inside-qemu.sh          "$LAB3/rootfs/root/inside-qemu.sh"

echo "==> rebuilding rootfs.ext2"
( cd "$LAB3" && mkfs.ext2 -F -d rootfs rootfs.ext2 >/dev/null )

echo "==> rebuilding sd.img"
( cd "$LAB3" && scripts/build-sd.sh sd.img )

echo
echo "deployed"
