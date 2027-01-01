/* SPDX-License-Identifier: EUPL-1.2 */
#include "kwm.h"

static void press(View *t, const char *s)
{
    while (*s)
        calc_key(t, *s++);
}

static int web_tests(void)
{
    struct web_page *p = &pages[0];
    char address[WEB_URL];
    p->cells = web_cells[0];
    web_parse(p, "<title>A &amp; B</title><STYLE>x</STYLE><!-- x > -->"
              "<script>ignore()</script><h1 id=top>Hi</h1>"
              "<p>A  &lt; &#66;&#x21;</p><a title='x > y' href=\"a?x=1&amp;y=2\">Go</a>");
    if (tr_strcmp(p->title, "A & B") || p->links != 1 || tr_strcmp(p->href[0], "a?x=1&y=2") ||
        p->marks != 1 || tr_strcmp(p->mark[0], "top") || p->offset[0] != 0)
        return 21;
    if (p->used != 12 || p->cells[0] != WEB_RADIX * WEB_HEADING + 'H' ||
        p->cells[10] != WEB_RADIX * WEB_LINK + 'G')
        return 22;
    for (int i = 0; i < 12; i++)
        if (p->cells[i] % WEB_RADIX != "Hi\nA < B!\nGo"[i])
            return 23;
    web_layout(p, 4);
    if (p->rows != 4 || p->link_row[0] != 3 || p->lines[2] != 7)
        return 24;
    web_layout(p, 13);
    if (p->rows != 3 || p->link_row[0] != 2)
        return 25;
    web_parse(p, "<pre> a  b\nC</pre><img alt=OK><script>unfinished");
    if (p->used != 10 || p->cells[0] != WEB_RADIX * WEB_CODE + ' ' ||
        p->cells[9] != 'K' || p->links || p->marks || p->title[0])
        return 26;
    web_parse(p, "abcdefgh<broken attr='");
    web_layout(p, 3);
    if (p->rows != 3 || p->lines[3] != 8 || p->lines[2] != 6)
        return 27;
    if (!web_resolve(address, "/", "example.com", 1) || tr_strcmp(address, "https://example.com/"))
        return 28;
    if (!web_resolve(address, "/tmp", "FILE.HTM", 1) || tr_strcmp(address, "/tmp/FILE.HTM"))
        return 29;
    if (!web_resolve(address, "https://a/b/c?p", "../d?q", 0) || tr_strcmp(address, "https://a/d?q"))
        return 30;
    if (!web_resolve(address, "http://a/b", "/etc/file", 0) || tr_strcmp(address, "http://a/etc/file"))
        return 31;
    if (web_resolve(address, "https://a/", "file:///etc/file", 0) ||
        web_resolve(address, "/tmp/file", "javascript:x", 0))
        return 32;
    if (!web_resolve(address, "https://a/b?c", "#go", 0) || tr_strcmp(address, "https://a/b?c#go"))
        return 33;
    tr_memset(web_source, 'z', WEB_URL);
    web_source[WEB_URL] = 0;
    if (web_resolve(address, "/tmp", web_source, 1))
        return 34;
    return 0;
}

/* These tests execute the very same KWM objects as the Linux image.
 * No syscall is expected or allowed on this arithmetic/editing path. */
int kwm_validate(void)
{
    View *t = &windows[0];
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
    t->log = logs[0];
    t->head = SCROLL - 1;
    t->used = SCROLL;
    kwm_print(t, "x\ty\n");
    if (t->used != SCROLL || t->head != 4 || kwm_log_cell(t, SCROLL-1) != 'x' ||
        kwm_log_cell(t, 0) != ' ' || kwm_log_cell(t, 2) != 'y' || kwm_log_cell(t, 3) != '\n')
        return 20;
    return web_tests();
}

/* Test the layout and keyboard state machine independently of framebuffer
 * I/O. Run with the same instruction and stack limits as kwm_validate. */
int kwm_tree_validate(void)
{
    desk.width = 486;
    desk.height = 324;
    wm_init("/web");
    if (!wm_new() || !wm_new() || desk.focus != 1 || wm.layers != 2 ||
        windows[0].w != 241 || windows[1].x != 244)
        return 1;
    wm_key('v', 0);
    if (!wm_new() || wm.layers != 3 || desk.focus != 2 ||
        windows[2].x != windows[1].x || windows[2].y != 155)
        return 2;
    windows[2].calc.value = 27;
    wm_key('r', 0);
    wm_input(UP);
    wm_input(27);
    wm_layout();
    if (windows[2].y != 164 || wm.mode || windows[1].h != 161)
        return 3;
    wm_key(UP, 0);
    if (desk.focus != 1) return 4;
    wm_key('w', 0);
    wm_layout();
    if (wm.layers != 2 || !wm.painted[1] || wm.painted[2] || windows[1].y != 13)
        return 5;
    wm_key(RIGHT, 0);
    wm_key('s', 0);
    wm_layout();
    if (desk.focus != 2 || windows[2].y != 26 || wm.painted[1])
        return 6;
    wm_key('0', 1);
    wm_layout();
    if (wm.owner[2] != 9 || wm.layers != 2 || wm.ws != 0)
        return 7;
    wm_key('0', 0);
    wm_layout();
    if (desk.focus != 2 || windows[2].calc.value != 27 ||
        tr_strcmp(windows[2].path, "/web") || wm.layers != 1)
        return 8;
    wm_key(' ', 1);
    wm_layout();
    int left = windows[2].x;
    wm_key(RIGHT, 1);
    wm_layout();
    if (windows[2].x != left + 12 || !wm.floating[2])
        return 9;
    wm_key('f', 0);
    wm_layout();
    if (windows[2].x != -1 || windows[2].h != 340)
        return 10;
    wm_key('q', 1);
    wm_layout();
    if (desk.focus != -1 || wm.layers || wm.space[9].full)
        return 11;
    wm_key('1', 0);
    wm_layout();
    wm_focus(0);
    wm_key(RIGHT, 1);
    wm_layout();
    if (windows[0].x <= windows[1].x || desk.focus != 0)
        return 12;
    desk.width = 324;
    desk.height = 216;
    wm_key('e', 0);
    wm_layout();
    if (wm.layers != 1 || !wm.painted[0] || windows[0].h < MIN_H)
        return 13;
    desk.width = 486;
    desk.height = 324;
    wm_layout();
    if (wm.layers != 2 || windows[0].y <= windows[1].y)
        return 14;
    return 0;
}

/* Moving a window preserves the view. Reusing its slot after close
 * must clear the previous owner's state. The Linux test fills both pools. */
static int validate_reuse(int app)
{
    desk.width = 486;
    desk.height = 324;
    wm_init("/");
    if (!wm_new()) return 1;
    View *t = &windows[desk.focus];
    if (!wm_reserve(t, app)) return 2;
    if (app == KWEB) {
        if (t->web != &pages[0] || t->web->cells != web_cells[0]) return 3;
        t->web->used = 27;
    } else {
        if (t->files != &folders[0]) return 4;
        t->files->count = 1;
    }
    wm_key('3', 1);
    if (desk.focus != -1 || desk.count != 1) return 5;
    wm_key('3', 0);
    if (desk.focus != 0 || !wm_reserve(t, app)) return 6;
    if (app == KWEB ? t->web->used != 27 : t->files->count != 1) return 7;
    wm_close();
    if (!wm_new() || desk.focus != 0 || !wm_reserve(t, app)) return 8;
    if (app == KWEB ? t->web != &pages[0] || t->web->used || t->web->selected != -1 :
                      t->files != &folders[0] || t->files->count) return 9;
    return 0;
}

int kwm_page_reuse(void)
{
    return validate_reuse(KWEB);
}

int kwm_folder_reuse(void)
{
    return validate_reuse(FILES);
}

int tde_validate(void)
{
    desk.width = 324;
    desk.height = 216;
    desk.tde = 1;
    wm_init("/");
    wm_pointer(12, 208, 0);
    wm_pointer(12, 208, 1);
    if (wm.mode != TDE_MENU || wm.choice != TERMINAL) return 1;
    tde_input('\r');
    if (desk.focus != 0 || !wm.floating[0]) return 2;
    tde_key('d', 0);
    tde_input('c');
    tde_input('\r');
    if (desk.focus != 1 || windows[1].app != CALC) return 3;
    calc_key(&windows[1], '9');
    tde_key('m', 0);
    if (desk.focus != 0 || wm.owner[1] != MINIMIZED) return 4;
    tde_key('d', 1);
    wm_layout();
    if (wm.layers || desk.focus != -1 || desk.count != 2) return 5;
    tde_key('d', 1);
    if (desk.focus != 0 || wm.owner[1] != MINIMIZED) return 6;
    tde_key('2', 0);
    tde_key('t', 0);
    wm_layout();
    if (wm.layers != 2 || windows[1].x != 163 || windows[1].calc.value != 9) return 7;
    tde_key(',', 0);
    if (wm.mode != TDE_PREFS) return 8;
    tde_input(UP);
    tde_input(UP);
    tde_input('\r');
    if (wm.tiled || !wm.floating[0] || !wm.floating[1]) return 9;
    tde_input(27);
    return wm.mode ? 10 : 0;
}
