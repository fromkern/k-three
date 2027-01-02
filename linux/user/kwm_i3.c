/* SPDX-License-Identifier: EUPL-1.2 */
/* All mode, menu and pointer decisions use the guest layout. */
#include "kwm.h"

#define WS_WIDTH 19
#define WS_BUTTON 700
#define MENU_BUTTON 720
#define TAB_BUTTON 740

static const char *app_name(int id)
{
    if (id == TERMINAL) return "terminal";
    if (id == MONITOR) return "stats";
    if (id == FILES) return "files";
    if (id == CALC) return "calc";
    if (id == KWEB) return "kweb";
    return "about";
}

static int matches(int app)
{
    const char *name = app_name(app);
    for (int i = 0; wm.input[i] && wm.input[i] != ' '; i++) {
        int c = wm.input[i];
        if (c >= 'A' && c <= 'Z') c += 32;
        if (!name[i] || name[i] != c) return 0;
    }
    return 1;
}

static void select_app(int delta)
{
    int app = wm.choice;
    for (int i = 0; i < KWEB; i++) {
        app += delta;
        if (app > KWEB) app = 1;
        if (app <= 0) app = KWEB;
        if (matches(app)) {
            wm.choice = app;
            return;
        }
    }
    wm.choice = 0;
}

static void launch(void)
{
    int chosen = wm.choice, n = 0;
    if (!chosen) return;
    while (wm.input[n] && wm.input[n] != ' ') n++;
    while (wm.input[n] == ' ') n++;
    if (wm.input[n] && chosen != KWEB) {
        wm.message = "Only KWeb takes an address";
        return;
    }
    wm.mode = 0;
    if (chosen == KWEB && wm.input[n]) {
        if (wm_reserve(0, KWEB) && wm_new()) web_open(&desk.term[desk.focus], wm.input + n);
    } else wm_launch(chosen);
}

void wm_input(int c)
{
    if (wm.mode == TDE_MENU || wm.mode == TDE_PREFS) {
        tde_input(c);
        return;
    }
    int enter = c == '\r' || c == '\n';
    if (c == 27) wm.mode = 0;
    else if (wm.mode == QUIT) {
        if (enter) desk.i3 = desk.count = 0;
        wm.mode = 0;
    } else if (wm.mode == SIZING) {
        int d = wm_direction(c);
        if (enter) wm.mode = 0;
        else if (d == LEFT || d == RIGHT) wm_resize(d == LEFT ? -12 : 12, 0);
        else if (d == UP || d == DOWN) wm_resize(0, d == UP ? -9 : 9);
    } else if (wm.mode == MENU) {
        if (enter) launch();
        else if (c == '\t' || c == DOWN || c == RIGHT) select_app(1);
        else if (c == UP || c == LEFT) select_app(-1);
        else {
            if ((c == 8 || c == 127) && wm.length) wm.length--;
            if (c == 21) wm.length = 0;
            if (c >= 32 && c <= 126 && wm.length < INPUT-1)
                wm.input[wm.length++] = c;
            wm.input[wm.length] = 0;
            wm.choice = 0;
            select_app(1);
        }
    }
}

static int menu_width(void)
{
    return desk.width - KWEB*38;
}

static void menu(void)
{
    int w = menu_width(), cols = (w-21)/6;
    int start = wm.length > cols ? wm.length-cols : 0;
    rect(0, 0, desk.width, 17, BLACK);
    rect(0, 16, desk.width, 1, GRAY);
    glyph(4, 4, '>', MINT);
    text(14, 4, wm.input+start, WHITE, cols);
    rect(14+6*(wm.length-start), 12, 5, 1, CYAN);
    if (!wm.choice) text(w+4, 4, "No match", PEACH, 8);
    for (int app = 1; app <= KWEB; app++) {
        int x = w+38*(app-1);
        if (!matches(app)) continue;
        if (wm.choice == app) rect(x, 0, 37, 16, SEA);
        text(x+3, 4, wm_name(app), WHITE, 5);
    }
}

static void bar(void)
{
    struct workspace *ws = &wm.space[wm.ws];
    int y = desk.height-BAR, w = desk.width;
    rect(0, y, w, BAR, BLACK);
    for (int i = 0; i < WORKSPACES; i++) {
        int x = i * WS_WIDTH;
        if (i == wm.ws || wm.space[i].focus >= 0) {
            rect(x, y+1, WS_WIDTH-1, 15, i == wm.ws ? SEA : GRAY);
            if (i == wm.ws) rect(x, y+1, WS_WIDTH-1, 1, CYAN);
        }
        number(x + (i == 9 ? 3 : 6), y+5, i+1,
               i == wm.ws ? WHITE : wm.space[i].focus >= 0 ? BLACK : GRAY, 2);
    }
    const char *label = wm.message;
    if (!label && wm.mode == SIZING) label = "resize";
    if (!label && ws->split) label = ws->split == HORIZONTAL ? "split h" :
        ws->split == VERTICAL ? "split v" : ws->split == STACKING ? "stack" : "tabs";
    if (!label && desk.focus >= 0 && wm.floating[desk.focus]) label = "float";
    if (label) text(197, y+5, label, wm.message ? PEACH : GOLD, (w-201)/6);
    else text(197, y+5, "T27", MINT, 3);
    if (desk.memory && !wm.message) {
        if (w > 400) {
            text(w-162, y+5, "RAM", GRAY, 3);
            meter(w-137, y+6, 35, desk.used_percent, MINT);
            number(w-97, y+5, desk.used_percent, WHITE, 3);
            glyph(w-78, y+5, '%', WHITE);
        }
        rect(w-65, y+4, 1, 9, GRAY);
        uptime(w-55, y+5);
    }
}

static void headers(struct container *p)
{
    for (int j = 0; j < p->count; j++) {
        int tab = p->shown == TABBED;
        int x = p->x + (tab ? p->w*j/p->count : 0);
        int w = tab ? p->x + p->w*(j+1)/p->count - x : p->w;
        int y = p->y + (tab ? 0 : 13*j);
        int id = wm_target(p->child[j]);
        rect(x, y, w-1, 12, j == p->current ? SEA : BLACK);
        if (w >= 36) text(x+4, y+3, wm_name(desk.term[id].app), WHITE, (w-5)/6);
        else number(x+1, y+3, id+1, WHITE, (w-1)/6);
    }
}

void wm_paint(void)
{
    struct workspace *ws = &wm.space[wm.ws];
    if (desk.tde && !wm.overlay.right &&
        (wm.mode == TDE_MENU || wm.mode == TDE_PREFS || wm.mode == QUIT)) {
        /* Opening a modal does not move any of the surfaces beneath it. */
        if (!ws->full) tde_panel();
        tde_overlay();
        return;
    }
    if (desk.tde && !ws->full && !desk.zoom && ws->root < 0) tde_desktop();
    else {
        wm.background = 0;
        rect(0, 0, desk.width, desk.height, BLACK);
    }
    if (!ws->full) {
        if (desk.tde) tde_panel();
        else bar();
        if (!desk.tde && !wm.layers) {
            int cx = desk.width/2, cy = desk.height/2;
            text(cx-78, cy-14, "Alt+Enter  Open a terminal", WHITE, 26);
            text(cx-78, cy,    "Alt+D      Launch an app", MINT, 26);
            text(cx-78, cy+14, "Alt+Shift+E  Exit to ksh", GRAY, 26);
        }
        for (int i = WINDOWS; i < NODES; i++)
            if (wm.node[i].shown >= TABBED && wm.node[i].headers) headers(&wm.node[i]);
    }
    wm_flush();
    for (int i = 0; i < wm.layers; i++) wm_window(wm.stack[i]);
    if (desk.tde) {
        tde_overlay();
        return;
    }
    if (wm.mode == MENU) menu();
    if (wm.mode == QUIT) {
        rect(0, 0, desk.width, 18, SEA);
        text(6, 5, "Exit KWM?  Enter to exit   Esc to stay", WHITE, 40);
    }
}

static int pick(int x, int y)
{
    struct workspace *ws = &wm.space[wm.ws];
    if (desk.tde && (wm.mode == TDE_MENU || wm.mode == TDE_PREFS ||
        wm.mode == QUIT || (!ws->full && y >= desk.height-BAR)))
        return tde_pick(x, y);
    if (wm.mode == QUIT) return 0;
    if (wm.mode == MENU) {
        if (y < 16 && x >= menu_width()) {
            int app = (x - menu_width())/38 + 1;
            if (matches(app)) return MENU_BUTTON + app;
        }
        return 0;
    }
    if (!ws->full && y >= desk.height-BAR)
        return x < WORKSPACES*WS_WIDTH ? WS_BUTTON + x/WS_WIDTH : 0;
    for (int i = wm.layers-1; i >= 0; i--) {
        int id = wm.stack[i];
        View *t = &desk.term[id];
        if (x < t->x || x >= t->x+t->w || y < t->y || y >= t->y+t->h) continue;
        wm_focus(id);
        int hit = wm_hit(t, x, y);
        if (hit == MOVE) {
            desk.grab_x -= t->x;
            desk.grab_y -= t->y;
        }
        return hit;
    }
    for (int i = WINDOWS; i < NODES; i++) {
        struct container *p = &wm.node[i];
        if (!p->shown || x < p->x || x >= p->x+p->w || y < p->y || y >= p->y+p->h)
            continue;
        if (y < p->y+p->headers) {
            int j = p->shown == STACKING ? (y-p->y)/13 :
                    ((x-p->x+1)*p->count - 1)/p->w;
            return TAB_BUTTON + wm_target(p->child[j]);
        }
        if (p->shown >= TABBED) continue;
        for (int j = 0; j+1 < p->count; j++) {
            struct container *q = &wm.node[p->child[j]];
            int offset = p->shown == HORIZONTAL ? x-q->x-q->w : y-q->y-q->h;
            if (offset >= 0 && offset < GAP) {
                wm.grab = i;
                wm.adjacent = j;
                return DIVIDER;
            }
        }
    }
    return desk.tde && ws->root < 0 && !ws->full ? tde_pick(x, y) : 0;
}

void wm_pointer(int x, int y, int release)
{
    int pressed = desk.pressed;
    desk.pressed = 0;
    if (x < 0 || y < 0 || x >= desk.width || y >= desk.height) return;
    if (!release) {
        desk.grab_x = x;
        desk.grab_y = y;
        desk.pressed = pick(x, y);
        if (wm.mode == MENU && !desk.pressed) wm.mode = 0;
        return;
    }
    if (!pressed) return;
    if (pressed == DIVIDER) {
        wm_drag(wm.grab, wm.adjacent,
                wm.node[wm.grab].shown == HORIZONTAL ? x-desk.grab_x : y-desk.grab_y);
    } else if (pressed == MOVE || pressed == RESIZE) {
        View *t = &desk.term[desk.focus];
        if (pressed == MOVE) {
            t->fx = bound(x-desk.grab_x, 0, desk.width-t->fw);
            t->fy = bound(y-desk.grab_y, 0, desk.height-BAR-t->fh);
        } else wm_resize(x-desk.grab_x, y-desk.grab_y);
    } else if (pressed >= TDE_BUTTON) {
        if (pressed == tde_pick(x, y)) tde_action(pressed);
    } else if (pressed >= WS_BUTTON) {
        if (pressed != pick(x, y)) return;
        if (pressed >= TAB_BUTTON) wm_focus(pressed - TAB_BUTTON);
        else if (pressed >= MENU_BUTTON) {
            wm.choice = pressed - MENU_BUTTON;
            launch();
        } else wm_key('0' + (pressed - WS_BUTTON + 1)%10, 0);
    } else if (desk.focus >= 0) {
        View *t = &desk.term[desk.focus];
        if (pressed == wm_hit(t, x, y)) wm_action(t, pressed);
    }
}
