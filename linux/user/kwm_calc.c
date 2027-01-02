/* SPDX-License-Identifier: EUPL-1.2 */
#include "kwm.h"

/* T represents a negative trit. T27 is symmetric, so negating any word
 * is exact. Division by three here rounds to the nearest balanced digit. */
static long trim(long value)
{
    long r = value % 3;
    return value / 3 + (r == 2 ? 1 : r == -2 ? -1 : 0);
}

static void balanced(long value, char *out)
{
    char rev[27];
    int n = 0;
    do {
        long r = value % 3;
        rev[n++] = !r ? '0' : r == 1 || r == -2 ? '1' : 'T';
        value = trim(value);
    } while (value);
    while (n)
        *out++ = rev[--n];
    *out = 0;
}

/* Reject before doing the operation. C division truncates toward zero. */
static int evaluate(struct calculator *c)
{
    long a = c->left, b = c->value, op = c->op;
    if (op == '-') {
        b = -b;
        op = '+';
    }
    if (op == '+') {
        if ((b > 0 && a > TR_WORD_MAX - b) || (b < 0 && a < TR_WORD_MIN - b))
            return 1;
        c->value = a + b;
    } else if (op == '*') {
        if (b && (a < 0 ? -a : a) > TR_WORD_MAX / (b < 0 ? -b : b))
            return 1;
        c->value = a * b;
    } else if (op == '/' || op == '%') {
        if (!b)
            return 2;
        c->value = op == '/' ? a / b : a % b;
    }
    return 0;
}

void calc_key(View *t, int key)
{
    struct calculator *c = &t->calc;
    long value, digit, base;
    if (key == 'C' || key == 'c' || key == 27) {
        c->value = c->left = c->error = c->op = c->fresh = 0;
        return;
    }
    if (c->error)
        return;
    if (key == 'B' || key == 'b') {
        c->ternary = !c->ternary;
        c->fresh = 1;
    } else if (key == 's' || key == 'S') {
        c->value = -c->value;
    } else if (key == 127 || key == 8 || key == '<') {
        c->value = c->ternary ? trim(c->value) : c->value / 10;
        c->fresh = 0;
    } else if (key == '+' || key == '-' || key == '*' || key == '/' ||
               key == '%' || key == '=' || key == '\r' || key == '\n') {
        c->error = evaluate(c);
        if (c->error)
            return;
        c->op = key == '=' || key == '\r' || key == '\n' ? 0 : key;
        c->left = c->value;
        c->fresh = 1;
    } else {
        value = c->fresh ? 0 : c->value;
        base = c->ternary ? 3 : 10;
        if (c->ternary && (key == 't' || key == 'T'))
            digit = -1;
        else if (key >= '0' && key <= (c->ternary ? '1' : '9'))
            digit = key - '0';
        else
            return;
        if (!c->ternary && value < 0)
            digit = -digit;
        /* MAX ends in +1 in balanced base three. An additional trit
         * beyond 26 significant trits cannot be cancelled by a -1. */
        if ((c->ternary && (value > TR_WORD_MAX / 3 || value < TR_WORD_MIN / 3)) ||
            (!c->ternary && (value < 0 ? -value : value) >
                            (TR_WORD_MAX - (digit < 0 ? -digit : digit)) / 10)) {
            c->error = 1;
            return;
        }
        c->value = value * base + digit;
        c->fresh = 0;
    }
}

static const char *keys(View *t)
{
    return t->calc.ternary ? "T01/C+-*%<Bs=" : "789/C456*<123-sB0=+%";
}

static int keypad(View *t)
{
    return t->h > 200 ? 100 : 63;
}

static int key_height(View *t)
{
    return (t->h - keypad(t) - 6) / (t->calc.ternary ? 3 : 4);
}

int calc_hit(View *t, int x, int y)
{
    int w = (t->w - 12) / 5, h = key_height(t);
    int slot;
    x -= t->x + 6;
    y -= t->y + keypad(t);
    if (x < 0 || y < 0 || x >= 5*w || y >= 4*h || x % w >= w-2 || y % h >= h-2)
        return 0;
    slot = y / h * 5 + x / w;
    if (t->calc.ternary && slot >= 12 && slot < 15)
        return '=';
    return slot < tr_strlen(keys(t)) ? keys(t)[slot] : 0;
}

static void readout(View *t)
{
    struct calculator *c = &t->calc;
    int x = t->x + 7, y = t->y + 20;
    int cols = (t->w - 14) / 6;
    char digits[28];
    text(x, y, c->ternary ? "BT " : "DEC", CYAN, 3);
    if (c->op) {
        number(x + 24, y, c->left, MINT, 14);
        glyph(x + 114, y, c->op, GOLD);
    } else
        text(x + 24, y, "T = -1", GRAY, 6);
    if (c->error)
        text(x, y + 15, c->error == 1 ? "T27 overflow  C:clear" : "Zero divisor  C:clear", PEACH, cols);
    else if (t->h > 200) {
        char dec[16];
        int len, pitch = (t->w - 14)/27;
        tr_format_long(c->value, dec, sizeof(dec));
        balanced(c->value, digits);
        len = tr_strlen(digits);
        large(x, y + 13, dec, WHITE, tr_strlen(dec)*12 <= t->w - 14 ? 2 : 1);
        text(x, y + 34, digits, GOLD, cols);
        if (len > cols)
            text(x, y + 43, digits + cols, GOLD, cols);
        for (int i = 0; i < 27; i++) {
            int d = i < 27 - len ? 0 : digits[i - (27 - len)];
            int hgt = d == '1' || d == 'T' ? 7 : 3;
            rect(x + i*pitch, y + 60 + (d == '1' ? -6 : 0), pitch - 1, hgt,
                 d == '1' ? CYAN : d == 'T' ? PEACH : d ? WHITE : GRAY);
        }
    } else {
        balanced(c->value, digits);
        text(x, y + 11, "10", GRAY, 2);
        number(x + 18, y + 11, c->value, WHITE, 14);
        text(x, y + 22, "BT", GRAY, 2);
        text(x + 18, y + 22, digits, GOLD, cols - 3);
        if (tr_strlen(digits) > cols - 3)
            text(x + 18, y + 31, digits + cols - 3, GOLD, cols - 3);
    }
}

void calc_draw(View *t)
{
    struct calculator *c = &t->calc;
    int x = t->x + 7, w = (t->w - 12) / 5, h = key_height(t);
    const char *buttons = keys(t);
    readout(t);
    for (int i = 0; buttons[i]; i++) {
        int bx = x - 1 + i % 5 * w, by = t->y + keypad(t) + i / 5 * h;
        int b = buttons[i];
        int color = b == '=' ? CYAN : b == 'C' ? PEACH :
            b == 'B' ? GOLD : (b == 'T' || (b >= '0' && b <= '9')) ? SEA : GRAY;
        int width = c->ternary && b == '=' ? 3*w : w;
        int scale = h >= 26 && width >= 26 ? 2 : 1;
        char cap[2];
        cap[0] = b;
        cap[1] = 0;
        rect(bx, by, width - 2, h - 2, color);
        large(bx + (width - 2 - 5*scale)/2, by + (h - 2 - 7*scale)/2,
              cap, color == SEA ? WHITE : BLACK, scale);
    }
}

void calc_refresh(View *t, int previous_base)
{
    int changed = previous_base != t->calc.ternary;
    rect(t->x+1, t->y+15, t->w-2, changed ? t->h-16 : keypad(t)-15, BLACK);
    if (changed) calc_draw(t);
    else readout(t);
}
