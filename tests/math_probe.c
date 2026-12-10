/* Numeric adapter for the independent Python arbitrary-precision oracle. */
#include "ternary.h"
#include <inttypes.h>
#include <stdio.h>

int main(void)
{
    int64_t a, b;
    unsigned shift;
    while (scanf("%" SCNd64 " %" SCNd64 " %u", &a, &b, &shift) == 3) {
        bt_word wa, wb, low, high, out;
        trit_t carry;
        if (!bt_word_from_i64(a, &wa) || !bt_word_from_i64(b, &wb)) return 1;
        bt_status status = bt_add(wa.t, wb.t, K3_TRITS, out.t, &carry);
        printf("%d %" PRId64 " %d ", status, bt_word_value(&out), carry);
        status = bt_sub(wa.t, wb.t, K3_TRITS, out.t, &carry);
        printf("%d %" PRId64 " %d ", status, bt_word_value(&out), carry);
        status = bt_mul(wa.t, wb.t, K3_TRITS, low.t, high.t);
        printf("%d %" PRId64 " %" PRId64 " ", status,
               bt_word_value(&low), bt_word_value(&high));
        status = bt_shl(wa.t, K3_TRITS, shift, out.t);
        printf("%d %" PRId64 " ", status, bt_word_value(&out));
        bt_shr(wa.t, K3_TRITS, shift, out.t);
        printf("%" PRId64 "\n", bt_word_value(&out));
    }
    return ferror(stdin) ? 1 : 0;
}
