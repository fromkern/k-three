/* Explicit unsigned-32 helpers on the existing experimental word C ABI.
 * k3cc --u32-runtime runtime/u32.s --stack 2000000 binary_runtime.c -o binary.s
 * k3asm --base 1000000 binary.s -o binary.k3b
 * k3vm --stack 2000000 -d binary.k3b
 * This is not a standard Linux C integer model.
 */
int sum5(int a, int b, int c, int d, int e) { return a+b+c+d+e; }
int main() {
    int local[1] = {7};
    if (__builtin_k3_u32_and(4294967295, 2147483648) != 2147483648) return -1;
    if (__builtin_k3_u32_or(2147483648, 1) != 2147483649) return -2;
    if (__builtin_k3_u32_xor(4294967295, 2147483648) != 2147483647) return -3;
    if (__builtin_k3_u32_not(0) != 4294967295) return -4;
    if (__builtin_k3_u32_add(4294967295, 2) != 1) return -5;
    if (__builtin_k3_u32_sub(0, 1) != 4294967295) return -6;
    if (__builtin_k3_u32_mul(2147483647, 4294967295) != 2147483649) return -7;
    if (__builtin_k3_u32_shl(4294967295, 31) != 2147483648) return -8;
    if (__builtin_k3_u32_shr(2147483648, 31) != 1) return -9;
    if (__builtin_k3_u32_clz(1) != 31) return -10;
    if (__builtin_k3_u32_div(4294967295, 65536) != 65535) return -11;
    if (__builtin_k3_u32_mod(4294967295, 65536) != 65535) return -12;
    if (local[0] != 7) return -13;
    return sum5(1,2,3,4,__builtin_k3_u32_add(16,__builtin_k3_u32_mul(1,16)));
}
