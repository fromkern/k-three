#!/bin/sh
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
K3ASM=${K3ASM:-"$ROOT/build/k3asm"}
K3VM=${K3VM:-"$ROOT/build/k3vm"}
K3DIS=${K3DIS:-"$ROOT/build/k3dis"}
TMP=${TMP:-"$ROOT/build/asm-ext-tests"}

rm -rf "$TMP"
mkdir -p "$TMP"

pass=0
fail=0

ok() {
    pass=$((pass + 1))
}

bad() {
    printf 'FAIL: %s: %s\n' "$1" "$2" >&2
    fail=$((fail + 1))
}

# Test 1: Character literals and ternary literals
cat << 'EOF' > "$TMP/literals.s"
    li r0, #'A'
    ldi r1, #'\n'
    ldi r2, #0t+0-
    halt
EOF
"$K3ASM" "$TMP/literals.s" -o "$TMP/literals.k3"
out=$("$K3DIS" "$TMP/literals.k3")
if printf '%s\n' "$out" | grep -Fq "LI r0, #65" && \
   printf '%s\n' "$out" | grep -Fq "LDI r1, #10" && \
   printf '%s\n' "$out" | grep -Fq "LDI r2, #8"; then
    ok
else
    bad literals "failed to parse character or ternary literals"
fi

# Test 2: .equ directive
cat << 'EOF' > "$TMP/equ_test.s"
.equ MY_VAL, 33
.equ CHAR_X, 'X'
    ldi r0, #MY_VAL
    li r1, #CHAR_X
    halt
EOF
"$K3ASM" "$TMP/equ_test.s" -o "$TMP/equ_test.k3"
out=$("$K3DIS" "$TMP/equ_test.k3")
if printf '%s\n' "$out" | grep -Fq "LDI r0, #33" && \
   printf '%s\n' "$out" | grep -Fq "LI r1, #88"; then
    ok
else
    bad equ_test "failed to evaluate .equ constants"
fi

# Test 3: Pseudoinstructions CLR, INC, DEC, PUSH, POP, RET
cat << 'EOF' > "$TMP/pseudo.s"
    clr r0
    inc r0
    dec r0
    push r0
    pop r1
    ret
EOF
"$K3ASM" "$TMP/pseudo.s" -o "$TMP/pseudo.k3"
out=$("$K3DIS" "$TMP/pseudo.k3")
if printf '%s\n' "$out" | grep -Fq "LDI r0, #0" && \
   printf '%s\n' "$out" | grep -Fq "ADDI r0, #1" && \
   printf '%s\n' "$out" | grep -Fq "ADDI r0, #-1" && \
   printf '%s\n' "$out" | grep -Fq "STORE r0, [r7]" && \
   printf '%s\n' "$out" | grep -Fq "LOAD r1, [r7]" && \
   printf '%s\n' "$out" | grep -Fq "JMP r6"; then
    ok
else
    bad pseudo "failed to expand pseudoinstructions"
fi

# Test 4: .string and .space
cat << 'EOF' > "$TMP/data.s"
msg:
    .string "Hi"
buf:
    .space 3
    halt
EOF
"$K3ASM" "$TMP/data.s" -o "$TMP/data.k3"
words=$("$K3DIS" -w "$TMP/data.k3")
# 'H' is 72, 'i' is 105, 0 terminator, then 3 zeroes
if printf '%s\n' "$words" | grep -Fq "0000: 72" && \
   printf '%s\n' "$words" | grep -Fq "0001: 105" && \
   printf '%s\n' "$words" | grep -Fq "0002: 0" && \
   printf '%s\n' "$words" | grep -Fq "0003: 0" && \
   printf '%s\n' "$words" | grep -Fq "0005: 0"; then
    ok
else
    bad data "failed to emit string and space"
fi

# Test 5: .include
cat << 'EOF' > "$TMP/inc_header.s"
.equ GREETING_LEN, 5
EOF

cat << 'EOF' > "$TMP/main.s"
.include "inc_header.s"
    ldi r0, #GREETING_LEN
    halt
EOF
"$K3ASM" "$TMP/main.s" -o "$TMP/main.k3"
out=$("$K3DIS" "$TMP/main.k3")
if printf '%s\n' "$out" | grep -Fq "LDI r0, #5"; then
    ok
else
    bad include "failed to process .include directive"
fi

# Test 6: compact binary .k3b output, magic, and auto-detection
cat << 'EOF' > "$TMP/binary.s"
    ldi r0, #7
    ldi r1, #1
loop:
    mul r1, r1, r0
    addi r0, #-1
    brnz r0, loop
    halt
EOF
"$K3ASM" -b "$TMP/binary.s" -o "$TMP/binary.k3b"
magic=$(od -An -tx1 -N4 "$TMP/binary.k3b" | tr -d ' \n')
if [ "$magic" = "7f4b3357" ] && \
   "$K3DIS" "$TMP/binary.k3b" | grep -Fq "MUL r1, r1, r0" && \
   "$K3VM" -d "$TMP/binary.k3b" | grep -Fq "r1 = 5040"; then
    ok
else
    bad binary "failed to write or read a compact binary image"
fi

# Test 7: -b picks a .k3b default output name
cp "$TMP/binary.s" "$TMP/bin2.s"
rm -f "$TMP/bin2.k3b"
( cd "$TMP" && "$K3ASM" -b bin2.s >/dev/null )
if [ -s "$TMP/bin2.k3b" ]; then
    ok
else
    bad binary_default "missing default .k3b output"
fi

# Regression: long ternary literals must be rejected before host overflow.
printf 'li r0, #0t++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++\n' > "$TMP/huge.s"
if "$K3ASM" "$TMP/huge.s" -o "$TMP/huge.k3" 2>"$TMP/huge.err"; then
    bad huge_literal "expected oversized ternary literal rejection"
else
    ok
fi

# Regression: a nonzero binary entry point must be used by the VM.
python3 - "$TMP/binary.k3b" "$TMP/entry.k3b" <<'PYTHON'
import sys
from pathlib import Path
image = bytearray(Path(sys.argv[1]).read_bytes())
image[8:12] = (5).to_bytes(4, 'little')  # HALT, bypassing factorial
Path(sys.argv[2]).write_bytes(image)
PYTHON
out=$("$K3VM" -d "$TMP/entry.k3b")
if printf '%s\n' "$out" | grep -Fxq 'r1 = 0' && \
   printf '%s\n' "$out" | grep -Fq 'status=halted steps=1 pc=5'; then
    ok
else
    bad entry_point "binary entry point was not honored"
fi

# Absolute include paths can exceed the old 63-byte operand buffer. Nested
# relative includes resolve from that file, independent of the caller directory.
long_dir="$TMP/include path longer than sixty three characters for assembler regression coverage"
mkdir -p "$long_dir" "$TMP/source"
printf '.equ LONG_VALUE, 57\n' > "$long_dir/nested.inc"
printf '.include "nested.inc"\n' > "$long_dir/header.inc"
absolute_dir=$(CDPATH= cd -- "$long_dir" && pwd)
printf '.include "%s/header.inc"\n    ldi r0, #LONG_VALUE\n    halt\n' "$absolute_dir" > "$TMP/source/absolute.s"
"$K3ASM" "$TMP/source/absolute.s" -o "$TMP/absolute.k3b"
out=$("$K3VM" -d "$TMP/absolute.k3b")
if printf '%s\n' "$out" | grep -Fxq 'r0 = 57'; then
    ok
else
    bad absolute_include "absolute/long/nested path was not preserved"
fi

# Bounded failures: overlong quoted operands used to stop consuming input.
python3 - "$TMP" <<'PYTHON'
from pathlib import Path
import sys
root=Path(sys.argv[1])
(root/'long-quoted.s').write_text("ldi r0, #'" + 'x'*200 + "'\n")
(root/'unclosed-quoted.s').write_text("ldi r0, #'" + 'x'*200 + "\n")
(root/'nul-include.s').write_text('.include "inc_header.s\\0ignored"\n')
(root/'trailing-string.s').write_text('.string "ok" ignored\n')
(root/'overlong-line.s').write_text('.ascii "'+'x'*1200+'"\n')
# Exactly 1023 source bytes without a trailing LF remain supported.
(root/'max-line.s').write_text('.ascii "'+'x'*1014+'"')
PYTHON
for name in long-quoted unclosed-quoted nul-include trailing-string overlong-line; do
    set +e
    timeout 5 "$K3ASM" "$TMP/$name.s" -o "$TMP/rejected.k3b" 2>"$TMP/$name.err"
    reject_rc=$?
    set -e
    if [ "$reject_rc" -eq 1 ] && grep -Eq 'malformed or oversized operand|source line exceeds' "$TMP/$name.err"; then
        ok
    else
        bad "$name" "expected prompt parser rejection; got exit $reject_rc"
    fi
done
"$K3ASM" "$TMP/max-line.s" -o "$TMP/max-line.k3b"
python3 - "$TMP/max-line.k3b" <<'PYTHON'
from pathlib import Path
import struct,sys
header=Path(sys.argv[1]).read_bytes()[:40]
assert struct.unpack('<4sHHQQQQ',header)[5] == 1014
PYTHON
ok

# Word alignment works at high bases and pads only the emitted image.
cat > "$TMP/alignment.s" <<'EOF'
    jmp aligned
    .align 729
aligned:
    ldi r0, #42
    halt
EOF
"$K3ASM" --base 4294967296 "$TMP/alignment.s" -o "$TMP/alignment.k3b"
out=$("$K3VM" -d "$TMP/alignment.k3b")
if printf '%s\n' "$out" | grep -Fxq 'r0 = 42' && \
   "$K3DIS" "$TMP/alignment.k3b" | grep -Fq '4294967652: LDI r0, #42'; then
    ok
else
    bad alignment "high word alignment or target relocation failed"
fi
printf '.align 0\n halt\n' > "$TMP/bad-align.s"
if "$K3ASM" "$TMP/bad-align.s" -o "$TMP/bad-align.k3b" 2>"$TMP/bad-align.err"; then
    bad bad_alignment "expected zero alignment rejection"
else
    if grep -Fq 'invalid word alignment' "$TMP/bad-align.err"; then ok; else bad bad_alignment "wrong diagnostic"; fi
fi
printf '.align 729\n halt\n' > "$TMP/overflow-align.s"
if "$K3ASM" --base 7625597484986 "$TMP/overflow-align.s" -o "$TMP/overflow-align.k3b" 2>"$TMP/overflow-align.err"; then
    bad overflow_alignment "expected namespace overflow rejection"
else
    if grep -Fq 'alignment exceeds address range' "$TMP/overflow-align.err"; then ok; else bad overflow_alignment "wrong diagnostic"; fi
fi

# Frame constants in large kernel objects survive every table expansion.
python3 - "$TMP/many-equ.s" <<'PYTHON'
from pathlib import Path
import sys
Path(sys.argv[1]).write_text(''.join(
    f'.equ __frame_{i}, {i+1}\n' for i in range(2049)) +
    '.set LAST, __frame_2048\n    li r0, LAST\n    li r1, __frame_2006\n'
    '    sub r0, r0, r1\n    li r1, __frame_0\n    halt\n')
PYTHON
"$K3ASM" "$TMP/many-equ.s" -o "$TMP/many-equ.k3b"
out=$("$K3VM" -d "$TMP/many-equ.k3b")
if printf '%s\n' "$out" | grep -Fxq 'r0 = 42' &&
   printf '%s\n' "$out" | grep -Fxq 'r1 = 1'; then
    ok
else
    bad many_equ "constant lost during table growth"
fi
printf '.equ %064d, 5\n    halt\n' 0 > "$TMP/long-equ.s"
if "$K3ASM" "$TMP/long-equ.s" -o "$TMP/long-equ.k3b" 2>"$TMP/long-equ.err"; then
    bad long_equ "accepted a truncated constant name"
elif grep -Fq 'constant name too long' "$TMP/long-equ.err"; then
    ok
else
    bad long_equ "wrong diagnostic"
fi

# Native C integration emits more than 1024 branch labels. Exercise growth,
# forward resolution and duplicate detection after several reallocations.
python3 - "$TMP/many-labels.s" <<'PYTHON'
from pathlib import Path
import sys
Path(sys.argv[1]).write_text('    jmp label_2048\n' + ''.join(
    f'label_{i}:\n    nop\n' for i in range(2048)) +
    'label_2048:\n    ldi r0,#42\n    halt\n')
PYTHON
"$K3ASM" "$TMP/many-labels.s" -o "$TMP/many-labels.k3b"
out=$("$K3VM" -d "$TMP/many-labels.k3b")
if printf '%s\n' "$out" | grep -Fxq 'r0 = 42'; then ok; else bad many_labels "forward label resolution failed"; fi
printf 'label_0:\n' >> "$TMP/many-labels.s"
if "$K3ASM" "$TMP/many-labels.s" -o "$TMP/many-labels.k3b" 2>"$TMP/many-labels.err"; then
    bad duplicate_after_growth "expected duplicate rejection"
else
    if grep -Fq "duplicate label 'label_0'" "$TMP/many-labels.err"; then ok; else bad duplicate_after_growth "wrong diagnostic"; fi
fi

# Drive the real supervisor pixel port and keep binary frames off stdout.
cat > "$TMP/present.s" <<'EOF'
    li r1, #6134
    li r0, #26
    store r0, [r1]
    li r1, #6140
    li r0, #1
    store r0, [r1]
    halt
EOF
"$K3ASM" "$TMP/present.s" -o "$TMP/present.k3b"
"$K3VM" -q --no-syscalls --framebuffer-fd 3 "$TMP/present.k3b" \
    3>"$TMP/frame.rgb3" >"$TMP/present.stdout"
if [ ! -s "$TMP/present.stdout" ] && python3 - "$TMP/frame.rgb3" <<'PYTHON'
import sys
from pathlib import Path
sys.exit(Path(sys.argv[1]).read_bytes() != bytes([26]) + bytes(324 * 216 - 1))
PYTHON
then
    ok
else
    bad framebuffer "pixel data leaked to stdout or failed to reach the sink"
fi
# Check incompatible options before image I/O, even with an absent input.
if "$K3VM" --no-io --framebuffer-fd 3 "$TMP/absent.k3b" 3>"$TMP/unused" 2>"$TMP/fb.err"; then
    bad framebuffer "accepted framebuffer without MMIO"
elif grep -Fq 'framebuffer requires MMIO' "$TMP/fb.err"; then
    ok
else
    bad framebuffer "missing MMIO conflict diagnostic"
fi

printf 'test_asm_extended: %d passed, %d failed\n' "$pass" "$fail"
[ "$fail" -eq 0 ]
