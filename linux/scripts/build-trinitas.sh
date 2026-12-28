#!/bin/sh
# SPDX-License-Identifier: EUPL-1.2
# Build in a new shadow. No writes to the original upstream source tree.
set -eu
target=selected
profile=--processes
if [ "${1:-}" = --vmlinux ] || [ "${1:-}" = --services ]; then
    if [ "$1" = --services ]; then profile=--services; fi
    target=vmlinux
    shift
fi
if [ "$#" != 2 ]; then
    echo "usage: $0 [--vmlinux|--services] /path/to/linux-6.18.67 new-build-directory" >&2
    exit 2
fi
root=$(CDPATH='' cd -- "$(dirname -- "$0")/../.." && pwd)
upstream=$(realpath -- "$1")
work=$(realpath -m -- "$2")
cd "$root"
if [ "$target" = vmlinux ]; then
    JOBS=${JOBS:-1}
fi
make -j"${JOBS:-4}" build/k3cc build/k3asm build/k3vm
python3 linux/scripts/probe-native-prepare.py --config trinitas_defconfig \
    --upstream "$upstream" --workdir "$work"
if [ "$target" = vmlinux ]; then
    python3 linux/scripts/make-t27-initramfs.py --workdir "$work" "$profile"
    make -j"$JOBS" -C "$work/source" O="$work/out" ARCH=k3 \
        CC="$root/tools/k3-linux-cc" LD="$root/tools/k3-linux-ld" vmlinux
    python3 tools/k3vmlinux.py "$work/out/vmlinux" -o "$work/out/vmlinux.k3b" \
        --map "$work/out/vmlinux.map.json"
    exit 0
fi
python3 linux/scripts/make-t27-initramfs.py --workdir "$work"
python3 linux/scripts/audit-native-link.py --workdir "$work" --build --large-image -j "${JOBS:-4}"
python3 linux/scripts/trace-native-boot.py --workdir "$work" --output "$work/image" --link-only
cp trinitas/build/linux/init.map.json "$work/image/"
cp "$work/initramfs.json" "$work/image/"
