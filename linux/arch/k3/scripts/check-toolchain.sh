#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-only
# Reject host compilers before producing misleading architecture objects.
set -eu
if [ "$#" -eq 0 ]; then
    echo 'usage: check-toolchain.sh COMPILER [COMPILER_OPTIONS...]' >&2
    exit 2
fi
if ! target=$("$@" -dumpmachine); then
    echo 'K3 toolchain check: compiler could not report its target' >&2
    exit 1
fi
case "$target" in
    k3-*) ;;
    *) echo "K3 toolchain check: unsupported compiler target '$target' (expected k3-*)" >&2
       exit 1 ;;
esac
if ! printf '#ifndef __K3__\n#error missing native K3 target macro\n#endif\n' |
    "$@" -E -x c - >/dev/null; then
    echo 'K3 toolchain check: native __K3__ target macro is missing' >&2
    exit 1
fi
