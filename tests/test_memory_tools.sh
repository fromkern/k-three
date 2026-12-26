#!/bin/sh
# Full-width assembler/image/compiler/debugger/Forth integration.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
K3ASM=${K3ASM:-"$ROOT/build/k3asm"}
K3VM=${K3VM:-"$ROOT/build/k3vm"}
K3CC=${K3CC:-"$ROOT/build/k3cc"}
K3DBG=${K3DBG:-"$ROOT/build/k3dbg"}
K3DIS=${K3DIS:-"$ROOT/build/k3dis"}
K3FORTH=${K3FORTH:-"$ROOT/build/k3forth"}
TMP=${TMP:-"$ROOT/build/memory-tool-tests"}
mkdir -p "$TMP"
pass=0
for base in 70000 4294967296 7625597484981; do
    "$K3ASM" --base "$base" "$ROOT/examples/high_address.s" -o "$TMP/high-$base.k3b"
    timeout 20 "$K3VM" -d -t "$TMP/high-$base.k3b" >"$TMP/run.out" 2>"$TMP/trace.out"
    grep -Fxq 'r0 = 42' "$TMP/run.out"
    grep -Fq 'status=halted steps=4' "$TMP/run.out"
    grep -Fq "pc=$base " "$TMP/trace.out"
    "$K3DIS" "$TMP/high-$base.k3b" >"$TMP/dis.out"
    grep -Fq "$base: LI r0, #42" "$TMP/dis.out"
    pass=$((pass + 1))
done
# Version 3 stores high base/entry independently, with no preceding zero padding.
python3 - "$TMP/high-7625597484981.k3b" <<'PY'
from pathlib import Path
import struct, sys
image = Path(sys.argv[1]).read_bytes()
magic, version, flags, entry, base, words, payload = struct.unpack('<4sHHQQQQ', image[:40])
assert (magic, version, flags) == (b'\x7fK3W', 3, 0)
assert entry == base == 7625597484981 and words == 6
assert len(image) == 40 + payload == 81
PY
pass=$((pass + 1))
# Text metadata has the same logical placement.
"$K3ASM" --base 4294967296 "$ROOT/examples/high_address.s" -o "$TMP/high.k3"
timeout 20 "$K3VM" -d "$TMP/high.k3" >"$TMP/text.out"
grep -Fq 'pc=4294967301' "$TMP/text.out"
pass=$((pass + 1))
if "$K3ASM" --base 7625597484986 "$ROOT/examples/high_address.s" -o "$TMP/bad.k3b" 2>"$TMP/bad.err"; then
    echo 'out-of-range image unexpectedly accepted' >&2; exit 1
fi
pass=$((pass + 1))
# Version 2 compatibility is exercised from an independently encoded old header.
"$K3ASM" "$ROOT/examples/high_address.s" -o "$TMP/low.k3b"
python3 - "$TMP/low.k3b" "$TMP/v2.k3b" <<'PY'
from pathlib import Path
import struct, sys
image = Path(sys.argv[1]).read_bytes()
_, _, _, entry, base, count, payload = struct.unpack('<4sHHQQQQ', image[:40])
assert base == 0
Path(sys.argv[2]).write_bytes(struct.pack('<4sHHIII', b'\x7fK3W', 2, 0, entry, count, payload) + image[40:])
PY
timeout 20 "$K3VM" -d "$TMP/v2.k3b" >"$TMP/v2.out"
grep -Fxq 'r0 = 42' "$TMP/v2.out"
pass=$((pass + 1))
# Compiler globals, strings, calls and a full-width stack all run in high memory.
cat >"$TMP/high.c" <<'C'
int g[1] = {7};
int sum(int a, int b, int c, int d, int e) { return a+b+c+d+e+g[0]; }
int main() { puts("high-memory\n"); return sum(1,2,3,4,5); }
C
"$K3CC" --stack 7625597484900 "$TMP/high.c" -o "$TMP/high-c.s"
"$K3ASM" --base 7625597482000 "$TMP/high-c.s" -o "$TMP/high-c.k3b"
timeout 20 "$K3VM" --stack 7625597484900 -d "$TMP/high-c.k3b" >"$TMP/c.out"
grep -Fxq 'high-memory' "$TMP/c.out"
grep -Fxq 'r0 = 22' "$TMP/c.out"
grep -Fxq 'r7 = -87' "$TMP/c.out"
pass=$((pass + 1))
# High debugger breakpoints, reset and image save/read preserve all address bits.
printf 'break 4294967300\ncontinue\nreset\ncontinue\nsave %s bin\nquit\n' "$TMP/saved.k3b" |
    timeout 20 "$K3DBG" -q "$TMP/high-4294967296.k3b" >"$TMP/dbg.out"
grep -Fq 'breakpoint at 4294967300' "$TMP/dbg.out"
grep -Fq 'pc=4294967296' "$TMP/dbg.out"
timeout 20 "$K3VM" -d "$TMP/saved.k3b" >"$TMP/saved.out"
grep -Fxq 'r0 = 42' "$TMP/saved.out"
pass=$((pass + 1))
printf 'continue\nreset\ncontinue\nregs\nquit\n' |
    timeout 20 "$K3DBG" -q --stack 7625597484900 "$TMP/high-c.k3b" >"$TMP/dbg-c.out"
grep -Fxq 'r0 = 22' "$TMP/dbg-c.out"
[ "$(grep -Fc 'status=halted' "$TMP/dbg-c.out")" -eq 2 ]
pass=$((pass + 1))
printf '13 dup * . cr\n' >"$TMP/high.fs"
K3ASM="$K3ASM" timeout 20 "$K3FORTH" --base 4294967296 "$TMP/high.fs" >"$TMP/forth.out"
grep -Fxq '169 ' "$TMP/forth.out"
pass=$((pass + 1))
# Existing low-address images larger than the old execution window run relocated.
printf '.space 7000\n    ldi r0, #19\n    halt\n' >"$TMP/large.s"
"$K3ASM" --base 10000 --entry 17000 "$TMP/large.s" -o "$TMP/large.k3b"
timeout 20 "$K3VM" -d "$TMP/large.k3b" >"$TMP/large.out"
grep -Fxq 'r0 = 19' "$TMP/large.out"
pass=$((pass + 1))
# A host syscall executes a child image at its high encoded entry point.
cat >"$TMP/parent.s" <<ASM
    li r0, child_path
    trap #26
    halt
child_path:
    .string "$TMP/high-4294967296.k3b"
ASM
"$K3ASM" "$TMP/parent.s" -o "$TMP/parent.k3"
timeout 20 "$K3VM" -d "$TMP/parent.k3" >"$TMP/parent.out"
grep -Fxq 'r0 = 0' "$TMP/parent.out"
pass=$((pass + 1))
# Allocation failure is reported before any guest instruction runs.
if timeout 20 "$K3VM" --memory-limit 304 "$TMP/high-4294967296.k3b" >"$TMP/limit.out" 2>"$TMP/limit.err"; then
    echo 'memory limit unexpectedly ignored' >&2; exit 1
fi
grep -Fq 'failed to load program' "$TMP/limit.err"
pass=$((pass + 1))

# Actual guest firmware maps user RAM, establishes a protected trap stack and returns via ERET.
"$K3ASM" "$ROOT/examples/supervisor_boot.s" -o "$TMP/supervisor.k3b"
timeout 20 "$K3VM" --control -d "$TMP/supervisor.k3b" >"$TMP/supervisor.out"
grep -Fxq 'K3' "$TMP/supervisor.out"
grep -Fxq 'r0 = 42' "$TMP/supervisor.out"
grep -Fq 'status=halted' "$TMP/supervisor.out"
set +e
timeout 20 "$K3VM" "$TMP/supervisor.k3b" >"$TMP/no-control.out" 2>&1
no_control_rc=$?
set -e
[ "$no_control_rc" -eq 2 ]
pass=$((pass + 1))

# The same user LOAD is retried after a real guest page-fault handler maps RAM.
"$K3ASM" "$ROOT/examples/demand_page.s" -o "$TMP/demand.k3b"
timeout 20 "$K3VM" --control -d -t "$TMP/demand.k3b" >"$TMP/demand.out" 2>"$TMP/demand.trace"
grep -Fxq 'r0 = 123' "$TMP/demand.out"
grep -Fxq 'r1 = 1' "$TMP/demand.out"
grep -Fq 'status=halted' "$TMP/demand.out"
[ "$(grep -Fc 'pc=59051 ' "$TMP/demand.trace")" -eq 2 ]
pass=$((pass + 1))

# No user TRAP: periodic IRQs preempt an infinite user loop without host hooks.
"$K3ASM" "$ROOT/examples/timer_preempt.s" -o "$TMP/timer.k3b"
timeout 20 "$K3VM" --control -d "$TMP/timer.k3b" >"$TMP/timer.out"
grep -Fxq 'r0 = 42' "$TMP/timer.out"
grep -Fxq 'r1 = 5' "$TMP/timer.out"
grep -Fq 'status=halted' "$TMP/timer.out"
awk '$1 == "r2" && $2 == "=" && $3 > 0 { found=1 } END { exit !found }' "$TMP/timer.out"
pass=$((pass + 1))

# Two real ASIDs share code VAs, preserve all registers and isolate data/stack.
"$K3ASM" "$ROOT/examples/process_switch.s" -o "$TMP/process.k3b"
timeout 20 "$K3VM" --control -d "$TMP/process.k3b" >"$TMP/process.out"
grep -Fxq 'r0 = 42' "$TMP/process.out"
grep -Fxq 'r1 = 2' "$TMP/process.out"
grep -Fxq 'r2 = 2' "$TMP/process.out"
grep -Fq 'status=halted' "$TMP/process.out"
pass=$((pass + 1))

python3 "$ROOT/tests/test_uart.py" "$K3ASM" "$K3VM" "$TMP"
pass=$((pass + 1))

printf 'test_memory_tools: %d passed, 0 failed\n' "$pass"
