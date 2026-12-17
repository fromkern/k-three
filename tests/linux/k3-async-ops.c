// SPDX-License-Identifier: GPL-2.0
#include <linux/async.h>
#include <asm/k3_async.h>

static void capture(void *data, async_cookie_t cookie)
{
    async_cookie_t *dest = data;
    *dest = cookie;
}

int k3_async_ops(void)
{
    async_cookie_t next = { 7625597484986UL, 0 };
    async_cookie_t first = k3_async_take(&next);
    async_cookie_t second = k3_async_take(&next);
    async_cookie_t seen = { 0, 0 };
    async_cookie_t end = { 7625597484986UL, 7625597484986UL };
    async_func_t callback = capture;
    const char *expected = "7625597484987";
    char text[27];
    int i;

    if (first.low != 7625597484986UL || first.high ||
        second.low || second.high != 1 || next.high != 1 || next.low != 1)
        return 1;
    if (k3_async_reached(first, second) || !k3_async_reached(second, first) ||
        !k3_async_reached(first, first) || k3_async_reached(next, end) ||
        !k3_async_reached(end, end))
        return 2;
    callback(&seen, second);
    if (seen.low || seen.high != 1)
        return 3;
    k3_async_decimal(text, seen);
    for (i = 0; i < 14; i++)
        if (text[i] != expected[i])
            return 4;
    return 0;
}
