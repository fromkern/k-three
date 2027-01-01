/* SPDX-License-Identifier: EUPL-1.2 */
#include "kwm.h"

/* floor(100*part/total), without overflowing a T27 intermediate. */
int percent(long part, long total)
{
    int lo = 0, hi = 100;
    while (lo < hi) {
        int mid = (lo + hi + 1) / 2;
        if (total / 100 * mid + (total % 100 * mid + 99) / 100 <= part)
            lo = mid;
        else
            hi = mid - 1;
    }
    return lo;
}

int process_rows(View *t)
{
    return bound((t->h - 86) / 10, 1, K3_ACTIVITY_ROWS);
}

void refresh_activity(View *t)
{
    struct k3_activity *s = &t->sample;
    long u = t->activity ? s->user_ms : 0;
    long k = t->activity ? s->system_ms : 0;
    long idle = t->activity ? s->idle_ms : 0;
    long total;
    int initial = !t->activity;
    t->activity = 0;
    if (tr_syscall(__NR_k3_activity, (long)s, sizeof(*s), t->process_top))
        return;
    if (initial && s->total > process_rows(t)) {
        t->process_top = s->total - process_rows(t);
        if (tr_syscall(__NR_k3_activity, (long)s, sizeof(*s), t->process_top))
            return;
    }
    if (!s->count && t->process_top) {
        t->process_top = 0;
        if (tr_syscall(__NR_k3_activity, (long)s, sizeof(*s), 0))
            return;
    }
    u = s->user_ms - u;
    k = s->system_ms - k;
    idle = s->idle_ms - idle;
    if (u < 0 || k < 0 || idle < 0 || k > TR_WORD_MAX - u || idle > TR_WORD_MAX - u - k)
        return;
    total = u + k + idle;
    if (total) {
        t->busy = percent(u + k, total);
        t->user = percent(u, total);
    }
    t->activity = 1;
}

static void gauge(View *t, int y, const char *name, int value, int color)
{
    int x = t->x + 7;
    text(x, y, name, MINT, 3);
    meter(x + 25, y + 1, t->w - 76, value, color);
    number(t->x + t->w - 32, y, value, WHITE, 3);
    glyph(t->x + t->w - 14, y, '%', GRAY);
}

void monitor_draw(View *t)
{
    int x = t->x + 7, y = t->y + 21;
    int cols = (t->w - 14) / 6;
    struct k3_activity *s = &t->sample;
    if (t->activity && t->busy >= 0) {
        gauge(t, y, "CPU", t->busy, CYAN);
        if (t->user)
            rect(x + 25, y + 1, bound((t->w - 76)*t->user/100, 1, t->w - 76), 5, MINT);
    } else
        text(x, y, t->activity ? "Awaiting CPU tick" : "CPU unavailable", PEACH, cols);
    if (desk.memory) {
        gauge(t, y + 12, "RAM", desk.used_percent, GOLD);
        text(x, y + 24, "UP", GRAY, 2);
        uptime(x + 18, y + 24);
    } else
        text(x, y + 12, "sysinfo unavailable", PEACH, cols);
    if (!t->activity)
        return;
    if (cols >= 21) {
        text(x + 76, y + 24, "PROC", GRAY, 4);
        number(x + 106, y + 24, s->total, WHITE, cols - 18);
    }
    rect(x - 2, y + 36, t->w - 10, 12, SEA);
    text(x, y + 38, "PID    S  NAME", WHITE, cols);
    for (int i = 0; i < process_rows(t) && i < s->count; i++) {
        struct k3_process_row *p = &s->rows[i];
        int ink = p->state == 'R' ? CYAN : MINT;
        int top = y + 51 + 10*i;
        number(x, top, p->pid, WHITE, 6);
        glyph(x + 42, top, p->state, ink);
        text(x + 60, top, p->name, ink, cols - 10);
    }
    if (t->h >= 265) {
        text(x, y + 178, "CPU time / ms", GRAY, cols);
        text(x, y + 191, "User", MINT, 4);
        number(x + 54, y + 191, s->user_ms, WHITE, cols - 9);
        text(x, y + 202, "Kernel", CYAN, 6);
        number(x + 54, y + 202, s->system_ms, WHITE, cols - 9);
        text(x, y + 213, "Idle+IO", GRAY, 7);
        number(x + 54, y + 213, s->idle_ms, WHITE, cols - 9);
        if (desk.memory) {
            text(x, y + 226, "RAM used", GOLD, 8);
            number(x + 54, y + 226, (desk.sys.totalram - desk.sys.freeram)*desk.sys.mem_unit,
                   WHITE, cols - 9);
            if (cols >= 27)
                text(x + 116, y + 226, "cells", GRAY, 5);
        }
    }
    text(x, t->y + t->h - 12, desk.live && t == &desk.term[desk.focus] ?
         "Live   PgUp / PgDn" : "F5 sample   PgDn", GRAY, cols);
}

void about_draw(View *t)
{
    int x = t->x + 7, y = t->y + 22, cols = (t->w - 14) / 6;
    if (t->h >= 250) {
        int scale = t->w > 200 ? 3 : 2;
        large(x, y + 4, "K-THREE", MINT, scale);
        y += 34;
        rect(x, y - 3, t->w - 14, 1, SEA);
    } else {
        text(x, y, "K-THREE", CYAN, 7);
        text(x + 58, y, "- 0 +", GOLD, 5);
    }
    text(x, y + 13, "Balanced ternary", MINT, cols);
    if (desk.kernel) {
        text(x, y + 28, desk.uts.sysname, WHITE, 6);
        text(x + 42, y + 28, desk.uts.release, WHITE, cols - 7);
    }
    if (desk.hardware) {
        text(x, y + 39, desk.cpu.model, MINT, cols);
        number(x, y + 50, desk.cpu.word_trits, WHITE, 2);
        text(x + 18, y + 50, "trits / word", GRAY, 12);
        number(x, y + 61, desk.cpu.page_cells, WHITE, 5);
        text(x + 30, y + 61, "cells / page", GRAY, 12);
        text(x, y + 72, "3^", WHITE, 2);
        number(x + 12, y + 72, desk.cpu.word_trits, WHITE, 2);
        text(x + 30, y + 72, "address space", GRAY, 13);
    } else
        text(x, y + 50, "hwprobe failed", PEACH, cols);
    text(x, y + 87, "k3cc  k3asm  k3ld", CYAN, cols);
    text(x, y + 98, "T27X  /  native ABI", MINT, cols);
    if (t->h >= 166) {
        text(x, y + 113, "Sparse MMU + ASIDs", GRAY, cols);
        number(x, y + 125, desk.width, WHITE, 3);
        glyph(x + 18, y + 125, 'x', GRAY);
        number(x + 24, y + 125, desk.height, WHITE, 3);
        text(x + 54, y + 125, "RGB / 27", GOLD, 8);
    }
    if (t->h >= 218 && desk.hardware) {
        number(x, y + 154, desk.cpu.registers, WHITE, 3);
        text(x + 18, y + 154, "registers", MINT, 9);
        number(x, y + 166, desk.cpu.ticks_per_second, WHITE, 5);
        text(x + 36, y + 166, "Hz guest tick", MINT, cols - 6);
        text(x, y + 181, "K3VM  /  Trinitas", CYAN, cols);
    }
}
