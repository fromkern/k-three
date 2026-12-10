#!/bin/sh
# Exercise Forth compilation, full-width values and literal filenames without a shell.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
K3FORTH=${K3FORTH:-"$ROOT/build/k3forth"}
K3ASM=${K3ASM:-"$ROOT/build/k3asm"}
K3VM=${K3VM:-"$ROOT/build/k3vm"}
TMP=${TMP:-"$ROOT/build/forth-tests"}
mkdir -p "$TMP"
pass=0
printf '2 3 + . cr\nbye\n' | K3ASM="$K3ASM" timeout 20 "$K3FORTH" > "$TMP/repl.out"
grep -Fq '> 5 ' "$TMP/repl.out"
pass=$((pass + 1))
cat > "$TMP/wide.fs" <<'FORTH'
: square dup * ;
12 square . cr
3812798742493 . cr
FORTH
K3ASM="$K3ASM" timeout 20 "$K3FORTH" "$TMP/wide.fs" > "$TMP/wide.out"
grep -Fxq '144 ' "$TMP/wide.out"
grep -Fxq '3812798742493 ' "$TMP/wide.out"
pass=$((pass + 1))
# A filename containing command substitution syntax must be passed literally.
name='$(touch FORTH_INJECTED).fs'
printf '7 . cr\n' > "$TMP/$name"
(cd "$TMP" && K3ASM="$K3ASM" timeout 20 "$K3FORTH" "$name" > literal.out)
grep -Fxq '7 ' "$TMP/literal.out"
[ ! -e "$TMP/FORTH_INJECTED" ]
pass=$((pass + 1))
K3ASM="$K3ASM" "$K3FORTH" "$TMP/wide.fs" -o "$TMP/emitted.s"
"$K3ASM" "$TMP/emitted.s" -o "$TMP/emitted.k3"
timeout 20 "$K3VM" -s 10000 "$TMP/emitted.k3" > "$TMP/emitted.out" </dev/null
grep -Fxq '144 ' "$TMP/emitted.out"
pass=$((pass + 1))
printf 'test_forth: %d passed, 0 failed\n' "$pass"
