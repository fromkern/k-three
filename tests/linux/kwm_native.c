/* SPDX-License-Identifier: EUPL-1.2 */
#include "kwm.h"

static void press(View *t, const char *s)
{
    while (*s)
        calc_key(t, *s++);
}

/* These tests execute the very same KWM objects as the Linux image.
 * No syscall is expected or allowed on this arithmetic/editing path. */
int kwm_validate(void)
{
    View *t = &desk.term[0];
    struct calculator *c = &t->calc;
    press(t, "b1T+11=");
    if (c->error || c->value != 6)
        return 1;
    press(t, "cT0*1T=");
    if (c->error || c->value != -6)
        return 2;
    press(t, "cT1<");
    if (c->value != -1)
        return 3;
    press(t, "c111111111111111111111111111");
    if (c->error || c->value != TR_WORD_MAX)
        return 4;
    press(t, "0");
    if (c->error != 1)
        return 5;
    press(t, "cTTTTTTTTTTTTTTTTTTTTTTTTTTT");
    if (c->error || c->value != TR_WORD_MIN)
        return 6;
    press(t, "-1=");
    if (c->error != 1)
        return 7;
    press(t, "cb3812798742494");
    if (c->error != 1)
        return 8;
    press(t, "c3812798742493*2=");
    if (c->error != 1)
        return 9;
    press(t, "c3812798742493+1=");
    if (c->error != 1)
        return 10;
    press(t, "c7s/2=");
    if (c->error || c->value != -3)
        return 11;
    press(t, "c7s%2=");
    if (c->error || c->value != -1)
        return 12;
    press(t, "c9/0=");
    if (c->error != 2)
        return 13;
    press(t, "c5+4*3=");
    if (c->error || c->value != 27)
        return 14;
    if (percent(TR_WORD_MAX - 1, TR_WORD_MAX) != 99 ||
        percent(TR_WORD_MAX, TR_WORD_MAX) != 100 || percent(1, 3) != 33)
        return 15;
    edit(t, 'b');
    edit(t, 'd');
    edit(t, LEFT);
    edit(t, 'c');
    edit(t, HOME);
    edit(t, 'a');
    if (tr_strcmp(t->input, "abcd") || t->cursor != 1)
        return 16;
    edit(t, DEL);
    edit(t, END);
    edit(t, 127);
    if (tr_strcmp(t->input, "ac") || t->cursor != 2)
        return 17;
    tr_strcpy_checked(t->history[0], INPUT, "pwd");
    t->saved = t->next = 1;
    edit(t, UP);
    if (tr_strcmp(t->input, "pwd"))
        return 18;
    edit(t, DOWN);
    if (tr_strcmp(t->input, "ac"))
        return 19;
    t->log = log_a;
    t->head = SCROLL - 1;
    t->used = SCROLL;
    kwm_print(t, "x\ty\n");
    if (t->used != SCROLL || t->head != 4 || t->log[SCROLL-1] != 'x' ||
        t->log[0] != ' ' || t->log[2] != 'y' || t->log[3] != '\n')
        return 20;
    return 0;
}
