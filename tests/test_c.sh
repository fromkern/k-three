#!/bin/sh
# Test suite for k3cc (K-Three C compiler).
#
# Each test compiles a small C program to K-Three assembly, assembles it with
# k3asm and runs it on k3vm, then checks the final machine state.

set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
K3CC=${K3CC:-"$ROOT/build/k3cc"}
K3ASM=${K3ASM:-"$ROOT/build/k3asm"}
K3VM=${K3VM:-"$ROOT/build/k3vm"}
TMP=${TMP:-"$ROOT/build/c-tests"}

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

# build NAME: compile $TMP/NAME.c and run it, leaving output in $out
build() {
    "$K3CC" "$TMP/$1.c" -o "$TMP/$1.s"
    "$K3ASM" "$TMP/$1.s" -o "$TMP/$1.k3"
    out=$(timeout 20 "$K3VM" -d -s 2000000 "$TMP/$1.k3" </dev/null)
}

expect_reg() {
    name=$1
    reg=$2
    want=$3
    if printf '%s\n' "$out" | grep -Fxq "$reg = $want" && \
       printf '%s\n' "$out" | grep -Fq "status=halted"; then
        ok
    else
        bad "$name" "expected $reg = $want"
    fi
}

# Test 1: Recursive factorial
cat << 'EOF' > "$TMP/fact.c"
int fact(int n) {
    if (n <= 1) {
        return 1;
    }
    return n * fact(n - 1);
}
int main() {
    int res = fact(5);
    return res;
}
EOF
build fact
expect_reg test_fact r0 120

# Test 2: While loop and arithmetic
cat << 'EOF' > "$TMP/loop.c"
int main() {
    int sum = 0;
    int i = 1;
    while (i <= 10) {
        sum = sum + i;
        i = i + 1;
    }
    return sum;
}
EOF
build loop
expect_reg test_loop r0 55

# Test 3: Multiple arguments and global variables
cat << 'EOF' > "$TMP/globals.c"
int g_val = 100;
int add3(int a, int b, int c) {
    return a + b + c + g_val;
}
int main() {
    int res = add3(5, 15, 30);
    return res;
}
EOF
build globals
expect_reg test_globals r0 150

# Test 4: for loop with initializer, condition and step
cat << 'EOF' > "$TMP/forloop.c"
int main() {
    int sum = 0;
    int i;
    for (i = 0; i < 10; i = i + 1) {
        sum = sum + i + 1;
    }
    return sum;
}
EOF
build forloop
expect_reg test_for r0 55

# Test 5: else-if chain
cat << 'EOF' > "$TMP/elseif.c"
int classify(int n) {
    if (n < 0) {
        return -1;
    } else if (n == 0) {
        return 0;
    } else {
        return 1;
    }
}
int main() {
    return classify(-5) + classify(0) * 10 + classify(7) * 100;
}
EOF
build elseif
expect_reg test_elseif r0 99

# Test 6: Nested calls inside expressions
cat << 'EOF' > "$TMP/nested.c"
int sq(int x) {
    return x * x;
}
int add(int a, int b) {
    return a + b;
}
int main() {
    return add(sq(3), sq(4)) + sq(add(1, 2));
}
EOF
build nested
expect_reg test_nested r0 34

# Test 7: print() writes the value to stdout
cat << 'EOF' > "$TMP/print.c"
int main() {
    print(42);
    return 0;
}
EOF
build print
if printf '%s\n' "$out" | grep -Fq "42"; then
    ok
else
    bad test_print "expected '42' on stdout"
fi

# Test 8: Branch distance larger than the 4-trit range of conditional jumps
cat << 'EOF' > "$TMP/longif.c"
int main() {
    int x = 0;
    if (x == 0) {
        x = x + 1; x = x + 1; x = x + 1; x = x + 1; x = x + 1;
        x = x + 1; x = x + 1; x = x + 1; x = x + 1; x = x + 1;
        x = x + 1; x = x + 1; x = x + 1; x = x + 1; x = x + 1;
        x = x + 1; x = x + 1; x = x + 1; x = x + 1; x = x + 1;
        x = x + 1; x = x + 1; x = x + 1; x = x + 1; x = x + 1;
        x = x + 1; x = x + 1; x = x + 1; x = x + 1; x = x + 1;
    }
    return x;
}
EOF
build longif
expect_reg test_long_branch r0 30

# Test 9: Globals declared between functions do not disturb the code stream
cat << 'EOF' > "$TMP/interleaved.c"
int first = 5;
int one() {
    return 1;
}
int second = 7;
int main() {
    return first + second + one();
}
EOF
build interleaved
expect_reg test_interleaved r0 13

# Test 10: division and modulo, including negative operands
cat << 'EOF' > "$TMP/divmod.c"
int main() {
    int a = 100;
    int b = 7;
    int q = a / b;
    int r = a % b;
    int nq = -100 / b;
    int nr = -100 % b;
    return q * 100 + r + nq * 100 + nr;
}
EOF
build divmod
expect_reg test_divmod r0 0

# Test 11: division by zero yields 0 instead of trapping
cat << 'EOF' > "$TMP/divzero.c"
int main() {
    int z = 0;
    return 5 / z + 5 % z;
}
EOF
build divzero
expect_reg test_divzero r0 0

# Test 12: tight operator spacing and unary minus
cat << 'EOF' > "$TMP/tight.c"
int main() {
    int x = 10;
    int y = -x + 3;
    return x-1 + y;
}
EOF
build tight
expect_reg test_tight r0 2

# Test 13: break and continue inside for loops
cat << 'EOF' > "$TMP/breakcont.c"
int main() {
    int sum = 0;
    int i;
    for (i = 1; i <= 20; i = i + 1) {
        if (i > 10) break;
        if (i % 2 == 0) continue;
        sum = sum + i;
    }
    return sum;
}
EOF
build breakcont
expect_reg test_break_continue r0 25

# Test 14: block-scoped locals are released (no stack leak) and nested loops
cat << 'EOF' > "$TMP/scope.c"
int main() {
    int i;
    int j;
    int n = 0;
    for (i = 0; i < 5; i = i + 1) {
        int a = i;
        for (j = 0; j < 5; j = j + 1) {
            int b = j;
            if (b == 2) continue;
            if (b == 4) break;
            n = n + 1;
        }
        if (a == 3) break;
    }
    return n;
}
EOF
build scope
expect_reg test_scope r0 12
if printf '%s\n' "$out" | grep -Fq "r7 = 6560"; then
    ok
else
    bad test_scope_stack "expected r7 = 6560 after balanced block scopes"
fi

# Test 16: local and global arrays
cat << 'EOF' > "$TMP/arrays.c"
int g[5];
int sum_arr() {
    int a[4];
    int i;
    int s = 0;
    for (i = 0; i < 4; i = i + 1) {
        a[i] = i * i;
    }
    for (i = 0; i < 4; i = i + 1) {
        s = s + a[i];
    }
    g[0] = s;
    g[1] = a[3];
    return g[0] + g[1];
}
int main() {
    return sum_arr();
}
EOF
build arrays
expect_reg test_arrays r0 23

# Test 17: bubble sort over a global array
cat << 'EOF' > "$TMP/sort.c"
int a[8];
int main() {
    int i;
    int j;
    int t;
    a[0] = 5; a[1] = 3; a[2] = 8; a[3] = 1;
    a[4] = 9; a[5] = 2; a[6] = 7; a[7] = 4;
    for (i = 0; i < 7; i = i + 1) {
        for (j = 0; j < 7 - i; j = j + 1) {
            if (a[j] > a[j + 1]) {
                t = a[j];
                a[j] = a[j + 1];
                a[j + 1] = t;
            }
        }
    }
    return a[0] * 100 + a[7];
}
EOF
build sort
expect_reg test_sort r0 109

# Test 18: array declared inside a loop body is released each iteration
cat << 'EOF' > "$TMP/arrscope.c"
int main() {
    int i;
    int total = 0;
    for (i = 0; i < 20; i = i + 1) {
        int a[8];
        a[0] = i;
        a[7] = i * 2;
        total = total + a[0] + a[7];
    }
    return total;
}
EOF
build arrscope
expect_reg test_array_scope r0 570
if printf '%s\n' "$out" | grep -Fq "r7 = 6560"; then
    ok
else
    bad test_array_scope_stack "expected r7 = 6560 after arrays in loop bodies"
fi

# Test 19: constant array initializers (local and global, zero-filled tail)
cat << 'EOF' > "$TMP/arrinit.c"
int g[5] = {1, -2, 3};
int main() {
    int a[4] = {10, 20};
    return a[0] + a[1] + a[2] + a[3] + g[0] + g[1] + g[2] + g[3] + g[4];
}
EOF
build arrinit
expect_reg test_array_init r0 32

# Test 20: invalid array initializers are rejected at compile time
cat << 'EOF' > "$TMP/arrinit_bad.c"
int main() {
    int a[2] = {1, 2, 3};
    return a[0];
}
EOF
if "$K3CC" "$TMP/arrinit_bad.c" -o "$TMP/arrinit_bad.s" 2>/dev/null; then
    bad test_array_init_overflow "expected too many initializers to fail"
else
    ok
fi

cat << 'EOF' > "$TMP/arrinit_bad2.c"
int main() {
    int x = 1;
    int a[2] = {x, 2};
    return a[0];
}
EOF
if "$K3CC" "$TMP/arrinit_bad2.c" -o "$TMP/arrinit_bad2.s" 2>/dev/null; then
    bad test_array_init_nonconst "expected non-constant initializer to fail"
else
    ok
fi

# Test 21: puts() emits null-terminated string literals with escapes
cat << 'EOF' > "$TMP/puts.c"
int main() {
    puts("Hello, K-Three!\n");
    puts("quote: \" slash: \\\n");
    return 0;
}
EOF
build puts
if printf '%s\n' "$out" | grep -Fq 'Hello, K-Three!' && \
   printf '%s\n' "$out" | grep -Fq 'quote: " slash: \'; then
    ok
else
    bad test_puts "expected decoded string output"
fi

# Test 22: puts() rejects non-string arguments
cat << 'EOF' > "$TMP/puts_bad.c"
int main() {
    puts(5);
    return 0;
}
EOF
if "$K3CC" "$TMP/puts_bad.c" -o "$TMP/puts_bad.s" 2>/dev/null; then
    bad test_puts_bad "expected puts(5) to fail"
else
    ok
fi

# Test 23: character literals with escapes
cat << 'EOF' > "$TMP/chars.c"
int main() {
    putc('A');
    putc('\n');
    putc('\\');
    putc('\'');
    putc('\n');
    print('z');
    return 0;
}
EOF
build chars
if printf '%s\n' "$out" | grep -Fq 'A' && \
   printf '%s\n' "$out" | grep -Fq "\'" && \
   printf '%s\n' "$out" | grep -Fq '122'; then
    ok
else
    bad test_chars "expected character literal output"
fi

# Test 24: empty character literals are rejected
cat << 'EOF' > "$TMP/chars_bad.c"
int main() {
    return '';
}
EOF
if "$K3CC" "$TMP/chars_bad.c" -o "$TMP/chars_bad.s" 2>/dev/null; then
    bad test_chars_bad "expected empty character literal to fail"
else
    ok
fi

# Test 25: logical operators short-circuit and yield 0/1
cat << 'EOF' > "$TMP/logic.c"
int boom() {
    print(999);
    return 1;
}
int main() {
    int a = 0;
    int b = 5;
    int r = 0;
    if (a || b) { r = r + 1; }
    if (a && b) { r = r + 100; }
    if (!a && !(b == 4)) { r = r + 10; }
    if (a != 0 && (b / a) > 0) { r = r + 100; }
    if (0 && boom()) { r = r + 100; }
    if (1 || boom()) { r = r + 1; }
    if (1 || 0 && 0) { r = r + 1; }
    if ((1 || 0) && 0) { r = r + 100; }
    return r;
}
EOF
build logic
expect_reg test_logic r0 13
if printf '%s\n' "$out" | grep -Fq '999'; then
    bad test_logic_shortcircuit "boom() was evaluated despite short-circuit"
else
    ok
fi

# Test 26: do/while loops with break/continue and the ternary operator
cat << 'EOF' > "$TMP/do.c"
int absv(int x) {
    return x < 0 ? -x : x;
}
int main() {
    int i = 0;
    int s = 0;
    do {
        i = i + 1;
        if (i == 3) { continue; }
        if (i > 5) { break; }
        s = s + i;
    } while (i < 10);
    return s * 100 + absv(-7) + absv(4);
}
EOF
build do
expect_reg test_do_ternary r0 1211

# Test 27: compound assignments on scalars, globals and array elements
cat << 'EOF' > "$TMP/compound.c"
int g = 10;
int main() {
    int x = 1;
    x += 4;
    x *= 3;
    x -= 2;
    x /= 2;
    x %= 4;
    g += x;
    g *= 2;
    int a[3] = {1, 2, 3};
    a[0] += 10;
    a[1] *= 5;
    a[2] -= 1;
    int y = -7;
    y /= 2;
    int z = -7;
    z %= 2;
    return a[0] + a[1] + a[2] + g + x * 10 +
           (y + 3) * 100 + (z + 1) * 1000;
}
EOF
build compound
expect_reg test_compound r0 67

# Test 28: prefix/postfix increment and decrement on scalars and arrays
cat << 'EOF' > "$TMP/incdec.c"
int g = 5;
int main() {
    int i = 0;
    int s = 0;
    int a[3] = {0, 0, 0};
    for (i = 0; i < 4; i++) {
        s += i;
    }
    int x = i++;
    int y = ++i;
    int z = a[0]++;
    int w = ++a[1];
    a[2]--;
    --g;
    return s * 1000 + x * 100 + y * 10 + z + w + a[0] + a[1] + a[2] + g;
}
EOF
build incdec
expect_reg test_incdec r0 6466

# Test 29: ++ requires an lvalue
cat << 'EOF' > "$TMP/inc_bad.c"
int main() {
    return ++5;
}
EOF
if "$K3CC" "$TMP/inc_bad.c" -o "$TMP/inc_bad.s" 2>/dev/null; then
    bad test_inc_bad "expected ++5 to fail"
else
    ok
fi

# Test 30: switch/case with fallthrough, default and break/continue
cat << 'EOF' > "$TMP/switch.c"
int classify(int x) {
    int r = 0;
    switch (x) {
    case 1:
        r = 10;
        break;
    case 2:
    case 3:
        r = 20;
        break;
    case -4:
        r = 40;
    default:
        r += 1;
    }
    return r;
}
int main() {
    int i;
    int s = 0;
    for (i = 0; i < 6; i++) {
        s = s + classify(i - 4);
    }
    int j = 0;
    int t = 0;
    while (j < 3) {
        j++;
        switch (j) {
        case 2:
            continue;
        default:
            t += j;
        }
        t += 100;
    }
    return s + t;
}
EOF
build switch
expect_reg test_switch r0 259

# Test 31: duplicate default labels are rejected
cat << 'EOF' > "$TMP/switch_bad.c"
int main() {
    switch (1) {
    default:
        break;
    default:
        break;
    }
    return 0;
}
EOF
if "$K3CC" "$TMP/switch_bad.c" -o "$TMP/switch_bad.s" 2>/dev/null; then
    bad test_switch_bad "expected duplicate default to fail"
else
    ok
fi

# Test 33: structs with scalar fields (local instance, read/write)
cat << 'EOF' > "$TMP/struct_basic.c"
struct Point {
    int x;
    int y;
};
int main() {
    struct Point p;
    p.x = 10;
    p.y = 20;
    return p.x + p.y;
}
EOF
build struct_basic
expect_reg test_struct_basic r0 30

# Test 34: struct with an array field (member array read/write)
cat << 'EOF' > "$TMP/struct_array.c"
struct Person {
    int age;
    int scores[3];
};
int main() {
    struct Person p;
    p.age = 25;
    p.scores[0] = 10;
    p.scores[1] = 20;
    p.scores[2] = 30;
    return p.age + p.scores[0] + p.scores[1] + p.scores[2];
}
EOF
build struct_array
expect_reg test_struct_array r0 85

# Test 35: global struct instance with compound member assignment
cat << 'EOF' > "$TMP/struct_global.c"
struct Point {
    int x;
    int y;
};
struct Point origin;
int main() {
    origin.x = 3;
    origin.y = 4;
    origin.x += 10;
    return origin.x * origin.y;
}
EOF
build struct_global
expect_reg test_struct_global r0 52

# Test 36: unknown member is rejected at compile time
cat << 'EOF' > "$TMP/struct_bad.c"
struct Point {
    int x;
    int y;
};
int main() {
    struct Point p;
    p.z = 1;
    return p.z;
}
EOF
if "$K3CC" "$TMP/struct_bad.c" -o "$TMP/struct_bad.s" 2>/dev/null; then
    bad test_struct_bad "expected unknown struct member to fail"
else
    ok
fi

# Test 37: pointer assignment and address-of (*p = val, &var)
cat << 'EOF' > "$TMP/ptr_assign.c"
int main() {
    int a = 10;
    int b = 20;
    int *p = &a;
    *p = 50;
    int *q = &b;
    *q += 5;
    return a + b;
}
EOF
build ptr_assign
expect_reg test_ptr_assign r0 75

# Test 38: pointer arithmetic on arrays (*(p + i) = val)
cat << 'EOF' > "$TMP/ptr_arith.c"
int main() {
    int arr[4] = {1, 2, 3, 4};
    int *p = &arr[0];
    *(p + 1) = 20;
    *(p + 2) += 30;
    *(p + 3) = *(p + 0) + 10;
    return arr[0] + arr[1] + arr[2] + arr[3];
}
EOF
build ptr_arith
expect_reg test_ptr_arith r0 65

# Test 39: pointer passed as function argument
cat << 'EOF' > "$TMP/ptr_func.c"
int update(int *ptr, int val) {
    *ptr = val * 2;
    return *ptr;
}
int main() {
    int x = 5;
    int res = update(&x, 15);
    return x + res;
}
EOF
build ptr_func
expect_reg test_ptr_func r0 60

# Test 40: #include "include/k3libc.h" and hardware driver library
cat << 'EOF' > "$TMP/libc_test.c"
#include "include/k3libc.h"
int main() {
    k3_init_heap(2000);
    int *buf = k3_malloc(8);
    k3_memset(buf, 15, 8);
    k3_leds_set(buf[0] + buf[7]); // 15 + 15 = 30
    return k3_leds_get(); // 30
}
EOF
# The library contains fixed heap/MMIO addresses. Keep executable words away
# from that data rather than relying on a particular generated code size.
"$K3CC" "$TMP/libc_test.c" -o "$TMP/libc_test.s"
"$K3ASM" --base 10000 "$TMP/libc_test.s" -o "$TMP/libc_test.k3"
out=$(timeout 20 "$K3VM" -d -s 2000000 "$TMP/libc_test.k3" </dev/null)
expect_reg test_libc_test r0 30

# Test 41: first-class string pointers (global, local, puts(var), char index)
cat << 'EOF' > "$TMP/str_first_class.c"
int *g_greeting = "K3-Hello\n";
int inspect_first(int *s) {
    puts(s);
    return s[0];
}
int main() {
    int *loc_str = "K3-World\n";
    puts(loc_str);
    int c1 = inspect_first(g_greeting); // 'K' = 75
    int c2 = loc_str[3]; // 'W' = 87
    return c1 + c2; // 75 + 87 = 162
}
EOF
build str_first_class
expect_reg test_str_first_class r0 162

# Test 42: the examples/c_hardware.c showcase compiles and runs
"$K3CC" "$ROOT/examples/c_hardware.c" -o "$TMP/c_hardware.s"
"$K3ASM" --base 10000 "$TMP/c_hardware.s" -o "$TMP/c_hardware.k3"
out=$("$K3VM" -d "$TMP/c_hardware.k3")
if printf '%s\n' "$out" | grep -Fq 'K-Three Bare-Metal C Hardware Showcase' && \
   printf '%s\n' "$out" | grep -Fq 'Disk DMA transfer: OK' && \
   printf '%s\n' "$out" | grep -Fq 'Hardware test completed successfully!' && \
   printf '%s\n' "$out" | grep -Fq 'r0 = 43'; then
    ok
else
    bad test_c_hardware "expected examples/c_hardware.c output"
fi

# Test 43: the examples/c_os.c shell compiles and runs
"$K3CC" "$ROOT/examples/c_os.c" -o "$TMP/c_os.s"
"$K3ASM" --base 10000 "$TMP/c_os.s" -o "$TMP/c_os.k3"
out=$("$K3VM" -d "$TMP/c_os.k3")
if printf '%s\n' "$out" | grep -Fq 'K-Three Operating System (Pure C Edition)' && \
   printf '%s\n' "$out" | grep -Fq 'Disk DMA Sector 3 Transfer: [PASSED]' && \
   printf '%s\n' "$out" | grep -Fq 'K3-OS C Shell' && \
   printf '%s\n' "$out" | grep -Fq 'r0 = 42'; then
    ok
else
    bad test_c_os "expected examples/c_os.c output"
fi

# Test 32: the examples/c_demo.c showcase compiles and runs
"$K3CC" "$ROOT/examples/c_demo.c" -o "$TMP/c_demo.s"
"$K3ASM" "$TMP/c_demo.s" -o "$TMP/c_demo.k3"
out=$("$K3VM" -d "$TMP/c_demo.k3")
if printf '%s\n' "$out" | grep -Fqx 'K-Three C demo' && \
   printf '%s\n' "$out" | grep -Fqx '28' && \
   printf '%s\n' "$out" | grep -Fqx 'fib(7) = 13' && \
   printf '%s\n' "$out" | grep -Fqx '100' && \
   printf '%s\n' "$out" | grep -Fq 'r0 = 41'; then
    ok
else
    bad test_c_demo "expected examples/c_demo.c output"
fi

# Regression: array identity must not depend on its number of elements.
cat << 'EOF' > "$TMP/one_array.c"
int g[1] = {7};
int first(int *p) { return p[0]; }
int main() {
    int a[1] = {10};
    a[0] += 2;
    ++a[0];
    g[0]++;
    int *p = a;
    return first(a) + p[0] + first(g);
}
EOF
build one_array
expect_reg one_array r0 34
expect_reg one_array_stack r7 6560

# Regression: CALL's r5 target scratch must not destroy argument five.
cat << 'EOF' > "$TMP/five_args.c"
int sum(int a, int b, int c, int d, int e) {
    if (a == 0) { return e; }
    return sum(0, b, c, d, e) + a + b + c + d;
}
int main() { return sum(1, 2, 3, 4, sum(0, 0, 0, 0, 17)); }
EOF
build five_args
expect_reg five_args r0 27
expect_reg five_args_stack r7 6560

# Full-width division must finish within the normal instruction budget.
cat << 'EOF' > "$TMP/wide_div.c"
int main() {
    return 3812798742493 / 3 + (-3812798742493 % 3);
}
EOF
build wide_div
expect_reg wide_div r0 1270932914163

cat << 'EOF' > "$TMP/overflow_literal.c"
#define BAD -9223372036854775808
int g = -BAD;
int main() { return g; }
EOF
if "$K3CC" "$TMP/overflow_literal.c" -o "$TMP/overflow_literal.s" 2>"$TMP/overflow_literal.err"; then
    bad overflow_literal "expected out-of-range macro to be rejected"
else
    ok
fi

# All native u32 builtins, nested calls, frame preservation and argument five.
"$K3CC" --u32-runtime "$ROOT/runtime/u32.s" --stack 2000000 \
    "$ROOT/examples/binary_runtime.c" -o "$TMP/binary-runtime.s"
"$K3ASM" --base 1000000 "$TMP/binary-runtime.s" -o "$TMP/binary-runtime.k3b"
out=$(timeout 20 "$K3VM" --stack 2000000 -d "$TMP/binary-runtime.k3b")
expect_reg u32_runtime r0 42
expect_reg u32_runtime_stack r7 2000000

if "$K3CC" "$ROOT/examples/binary_runtime.c" -o "$TMP/no-runtime.s" 2>"$TMP/no-runtime.err"; then
    bad no_runtime "expected explicit runtime selection"
else
    if grep -Fq 'requires --u32-runtime PATH' "$TMP/no-runtime.err"; then ok; else bad no_runtime "missing diagnostic"; fi
fi
printf 'int main() { return __builtin_k3_u32_mul(1); }\n' > "$TMP/builtin-arity.c"
if "$K3CC" --u32-runtime "$ROOT/runtime/u32.s" "$TMP/builtin-arity.c" -o "$TMP/arity.s" 2>"$TMP/arity.err"; then
    bad builtin_arity "expected wrong argument count rejection"
else
    if grep -Fq 'expects 2 arguments' "$TMP/arity.err"; then ok; else bad builtin_arity "missing diagnostic"; fi
fi
if "$K3CC" --u32-runtime "$TMP/missing-runtime.s" "$ROOT/examples/binary_runtime.c" -o "$TMP/missing.s" 2>"$TMP/missing.err"; then
    bad missing_runtime "expected library read failure"
else
    if [ ! -e "$TMP/missing.s" ] && grep -Fq 'cannot open u32 runtime' "$TMP/missing.err"; then ok; else bad missing_runtime "failed after output creation"; fi
fi
python3 - "$TMP/nul-source.c" <<'PYTHON'
from pathlib import Path
import sys
Path(sys.argv[1]).write_bytes(b'int main() { return 0; }\0ignored')
PYTHON
if "$K3CC" "$TMP/nul-source.c" -o "$TMP/nul-source.s" 2>"$TMP/nul-source.err"; then
    bad nul_source "expected embedded source NUL rejection"
else
    if grep -Fq 'embedded NUL in source' "$TMP/nul-source.err"; then ok; else bad nul_source "missing diagnostic"; fi
fi
if printf 'int main() { return 0; }\n' | "$K3CC" /dev/stdin -o "$TMP/pipe.s" 2>"$TMP/pipe.err"; then
    bad unseekable_source "expected size/read failure for pipe input"
else
    if grep -Fq 'cannot determine source size' "$TMP/pipe.err"; then ok; else bad unseekable_source "missing diagnostic"; fi
fi
if "$K3CC" --u32-runtime "$ROOT/runtime/u32.s" "$ROOT/examples/binary_runtime.c" -o /dev/full 2>"$TMP/full.err"; then
    bad output_failure "expected write/close failure"
else
    if grep -Fq 'output/runtime I/O failed' "$TMP/full.err"; then ok; else bad output_failure "missing diagnostic"; fi
fi

# Native T27 object units match the actual storage layout, not packed trytes.
cat > "$TMP/native-abi.c" <<'EOF'
typedef int word;
struct S { int a; int values[3]; int b; };
int g[4];
word identity(word n);
word identity(word n) { return n; }
int main() {
    struct S s;
    int a[3];
    int *p=&s;
    s.a=11; s.b=22;
    if (sizeof(int)!=1 || sizeof(char)!=1 || sizeof(int*)!=1 || sizeof(void*)!=1) return -1;
    if (sizeof(a)!=3 || sizeof(g)!=4 || sizeof(struct S)!=5) return -2;
    if (sizeof(s.values)!=3 || sizeof(a[0])!=1 || sizeof(int[3])!=3) return -3;
    if (__builtin_offsetof(struct S,b)!=4 || _Alignof(struct S)!=1) return -4;
    if (__K3_C_ABI_VERSION__!=1 || __K3_WORD_TRITS__!=27 || __K3_TRYTE_TRITS__!=9) return -5;
    if (identity(__K3_WORD_MAX__)!=3812798742493) return -6;
    return p[0]+p[4];
}
EOF
build native-abi
expect_reg native_abi r0 33
expect_reg native_abi_stack r7 6560

# Taking addresses of pointer elements and aggregate fields preserves the base.
cat > "$TMP/native-address.c" <<'EOF'
struct S { int a; int b[3]; int c; };
int global[3];
int *gp;
struct S gs;
int main() {
    struct S s;
    int a[3];
    int *p=a;
    int *q=&p[2];
    *q=17;
    gp=global;
    q=&gp[1];
    *q=23;
    q=&s.b[1];
    *q=31;
    q=&gs.c;
    *q=37;
    return a[2]+global[1]+s.b[1]+gs.c;
}
EOF
build native-address
expect_reg native_address r0 108

cat > "$TMP/native-string-size.c" <<'EOF'
int main() { return sizeof("abc")+sizeof("a\n")+sizeof("a\0b"); }
EOF
build native-string-size
expect_reg native_string_size r0 11

for type in Unknown void; do
    printf 'int main() { return sizeof(%s); }\n' "$type" > "$TMP/bad-sizeof.c"
    if "$K3CC" "$TMP/bad-sizeof.c" -o "$TMP/bad-sizeof.s" 2>"$TMP/bad-sizeof.err"; then
        bad bad_sizeof "expected unknown/incomplete type rejection"
    else
        if grep -Eq 'unknown sizeof|sizeof incomplete type' "$TMP/bad-sizeof.err"; then ok; else bad bad_sizeof "missing diagnostic"; fi
    fi
done
printf 'struct S { int a; }; int main() { return __builtin_offsetof(struct S, missing); }\n' > "$TMP/bad-offset.c"
if "$K3CC" "$TMP/bad-offset.c" -o "$TMP/bad-offset.s" 2>"$TMP/bad-offset.err"; then
    bad bad_offset "expected unknown field rejection"
else
    if grep -Fq 'unknown offsetof type/field' "$TMP/bad-offset.err"; then ok; else bad bad_offset "missing diagnostic"; fi
fi

# Kernel/library mode has no implicit main or stack initialization.
printf 'int kernel_entry(int n) { return n+2; }\n' > "$TMP/native-library.c"
"$K3CC" --no-startup "$TMP/native-library.c" -o "$TMP/native-library.s"
cat > "$TMP/native-library-start.s" <<'EOF'
    li r7, #6560
    ldi r0, #40
    call fn_kernel_entry
    halt
    .include "native-library.s"
EOF
"$K3ASM" "$TMP/native-library-start.s" -o "$TMP/native-library.k3b"
out=$(timeout 20 "$K3VM" -d "$TMP/native-library.k3b")
expect_reg native_library r0 42
expect_reg native_library_stack r7 6560

# Declarations agree across prototypes/forward definitions, including the
# fifth stack argument. Empty parameter lists mean zero in this C subset.
cat > "$TMP/call-signatures.c" <<'EOF'
int sum5(int a,int b,int c,int d,int e);
int sum5(int aa,int bb,int cc,int dd,int ee);
int main(){return sum5(10,10,10,10,2);}
int sum5(int a,int b,int c,int d,int e){return a+b+c+d+e;}
EOF
"$K3CC" "$TMP/call-signatures.c" -o "$TMP/call-signatures.s"
"$K3ASM" "$TMP/call-signatures.s" -o "$TMP/call-signatures.k3b"
out=$(timeout 20 "$K3VM" -d "$TMP/call-signatures.k3b")
expect_reg call_signatures r0 42
expect_reg call_signatures_stack r7 6560

check_rejected_compile() {
    reject_name=$1
    reject_pattern=$2
    printf '%s\n' "$3" > "$TMP/rejected-call.c"
    printf 'preserved output\n' > "$TMP/protected.s"
    if "$K3CC" "$TMP/rejected-call.c" -o "$TMP/protected.s" >"$TMP/rejected-call.out" 2>"$TMP/rejected-call.err"; then
        bad "$reject_name" "expected compile-time rejection"
    elif grep -Fq "$reject_pattern" "$TMP/rejected-call.err" && \
         [ "$(cat "$TMP/protected.s")" = 'preserved output' ] && [ ! -s "$TMP/rejected-call.out" ]; then
        ok
    else
        bad "$reject_name" "diagnostic, output preservation or stdout mismatch"
    fi
}
check_rejected_compile forward_arity 'expects 2 arguments, got 1' \
    'int main(){return f(1);} int f(int a,int b){return a+b;}'
check_rejected_compile prototype_arity 'expects 1 argument, got 2' \
    'int f(int a); int main(){return f(1,2);}'
check_rejected_compile conflicting_prototypes 'conflicting declaration' \
    'int f(int a); int f(int a,int b); int main(){return 0;}'
check_rejected_compile duplicate_function 'duplicate definition' \
    'int f(){return 1;} int f(){return 2;} int main(){return f();}'
check_rejected_compile undeclared_function "undeclared function 'missing'" \
    'int main(){return missing(1);}'
check_rejected_compile unknown_builtin "undeclared function '__builtin_k3_u32_mullo'" \
    'int main(){return __builtin_k3_u32_mullo(1,2);}'
check_rejected_compile startup_arity 'startup requires a declared zero-argument main' \
    'int main(int arg){return arg;}'
check_rejected_compile missing_main 'startup requires a declared zero-argument main' \
    'int library(){return 42;}'
check_rejected_compile parse_output_preservation 'expected primary expression' \
    'int main(){int value=; return value;}'

mkdir -p "$TMP/unreadable-runtime-directory"
printf 'int main(){return __builtin_k3_u32_add(1,2);}\n' > "$TMP/runtime-read-failure.c"
printf 'preserved output\n' > "$TMP/protected.s"
if "$K3CC" --u32-runtime "$TMP/unreadable-runtime-directory" "$TMP/runtime-read-failure.c" \
   -o "$TMP/protected.s" >"$TMP/runtime-read.out" 2>"$TMP/runtime-read.err"; then
    bad runtime_read_preservation "expected runtime read rejection"
elif grep -Fq 'staged output/runtime I/O failed' "$TMP/runtime-read.err" && \
     [ "$(cat "$TMP/protected.s")" = 'preserved output' ] && [ ! -s "$TMP/runtime-read.out" ]; then
    ok
else
    bad runtime_read_preservation "runtime failure did not preserve output"
fi

"$K3CC" "$TMP/call-signatures.c" > "$TMP/compiler-stdout.s"
"$K3ASM" "$TMP/compiler-stdout.s" -o "$TMP/compiler-stdout.k3b"
out=$(timeout 20 "$K3VM" -d "$TMP/compiler-stdout.k3b")
expect_reg compiler_stdout r0 42

cat > "$TMP/native-casts.c" <<'EOF'
typedef int word;
int main(){
 int value=40;
 int *p=(int*)&value;
 if((word)-3812798742493!=-3812798742493) return -1;
 if((int)3812798742493!=3812798742493) return -2;
 return *(int*)p+(int)(1+1);
}
EOF
"$K3CC" "$TMP/native-casts.c" -o "$TMP/native-casts.s"
"$K3ASM" "$TMP/native-casts.s" -o "$TMP/native-casts.k3b"
out=$(timeout 20 "$K3VM" -d "$TMP/native-casts.k3b")
expect_reg native_word_casts r0 42
expect_reg native_cast_stack r7 6560

check_rejected_compile const_requires_type "type specifier" \
    'int main(){const value=42;return value;}'
check_rejected_compile enum_requires_declarator "identifier in declaration" \
    'int main(){enum value=42;return value;}'
check_rejected_compile static_after_external 'conflicting declaration' \
    'int f();static int f(){return 42;}int main(){return f();}'
check_rejected_compile missing_static_definition "static function 'f' has no definition" \
    'static int f();int main(){return f();}'
cat > "$TMP/static-global.c" <<'EOF'
static int value=42;
int main(){return value;}
EOF
"$K3CC" "$TMP/static-global.c" -o "$TMP/static-global.s"
"$K3ASM" "$TMP/static-global.s" -o "$TMP/static-global.k3b"
out=$(timeout 20 "$K3VM" -d "$TMP/static-global.k3b")
expect_reg static_global r0 42
expect_reg static_global_stack r7 6560
check_rejected_compile unsupported_static_local 'static local storage is not implemented' \
    'int main(){static int value=42;return value;}'

printf 'test_c: %d passed, %d failed\n' "$pass" "$fail"
[ "$fail" -eq 0 ]
