/* SPDX-License-Identifier: EUPL-1.2 */
/* Tria Desktop. One guest session, one KWM tree, no extra framebuffer. */
#include "kwm.h"

#define START TDE_BUTTON
#define TILE 801
#define SHOW 802
#define CANCEL 803
#define CONFIRM 804
#define TASK 810
#define ITEM 830
#define PREF 850
#define LOGOUT 8
#define PREF_COUNT 6

int tde_icons(void)
{
    return desk.width == 324 ? 4 : 6;
}

int tde_pitch(void)
{
    return desk.width == 324 ? 47 : 50;
}

int tde_shortcut(int index)
{
    if (!index) return TERMINAL;
    if (index == 1) return FILES;
    if (index == 2) return KWEB;
    if (index == 3) return TDE_SETTINGS;
    return index == 4 ? MONITOR : CALC;
}

const char *tde_label(int app)
{
    if (app == TERMINAL) return "Terminal";
    if (app == MONITOR) return "Monitor";
    if (app == FILES) return "Files";
    if (app == KWEB) return "KWeb";
    if (app == CALC) return "Calc";
    if (app == ABOUT) return "About";
    if (app == TDE_SETTINGS) return "Settings";
    return "Log out";
}

static int layout_x(void)
{
    return desk.width - (desk.width == 324 ? 112 : 170);
}

static int task_width(void)
{
    if (!desk.count) return 0;
    return bound((layout_x()-54)/desk.count, 1, 78);
}

/* Task order follows allocated window IDs, independent of the z order. */
static int task_at(int index)
{
    for (int i = 0; i < WINDOWS; i++)
        if (desk.term[i].visible && !index--) return i;
    return -1;
}

void tde_panel(void)
{
    int w = desk.width, y = desk.height-BAR, accent = tde_accent();
    int b = layout_x(), width = task_width();
    rect(0, y, w, BAR, BLACK);
    rect(0, y, w, 1, accent);
    rect(0, y+1, 49, BAR-1, accent);
    for (int i = 0; i < 3; i++)
        rect(6+i*4, y+9-i*3, 3, 4+i*3, BLACK);
    text(23, y+5, "TDE", BLACK, 3);
    for (int j = 0; j < desk.count; j++) {
        int id = task_at(j), x = 52+j*width;
        int active = id == desk.focus, hidden = wm.owner[id] == MINIMIZED;
        int ink = active ? WHITE : hidden ? GRAY : MINT;
        if (active) rect(x, y+2, width-1, BAR-2, SEA);
        if (!hidden) rect(x, y+14, width-1, 2, active ? accent : ICE);
        if (width >= 36)
            text(x+4, y+5, wm_name(desk.term[id].app), ink, (width-6)/6);
        else number(x+2, y+5, j+1, ink, 2);
    }
    rect(b, y+3, 1, 11, GRAY);
    text(b+5, y+5, wm.tiled ? "Tile" : "Float", accent, 5);
    if (desk.memory) {
        if (w > 400) {
            text(b+42, y+5, "RAM", GRAY, 3);
            number(b+66, y+5, desk.used_percent, WHITE, 3);
            glyph(b+85, y+5, '%', accent);
        }
        text(w-71, y+5, "UP", GRAY, 2);
        uptime(w-56, y+5);
    }
    rect(w-10, y+2, 1, 13, GRAY);
    rect(w-7, y+3, 5, 11, accent);
}

static void panel_box(int x, int y, int w, int h, const char *title)
{
    wm.overlay.left = x;
    wm.overlay.top = y;
    wm.overlay.right = x+w+3;
    wm.overlay.bottom = y+h+3;
    rect(x+3, y+3, w, h, BLACK);
    rect(x, y, w, h, tde_accent());
    rect(x+1, y+16, w-2, h-17, BLACK);
    text(x+7, y+5, title, BLACK, (w-12)/6);
}

static const char *setting(int row)
{
    if (row == 1) return "Dusk";
    if (row == 2) return "Lagoon";
    if (row == 3) return "Ember";
    if (row == 4) return wm.plain ? "Wallpaper    Solid" : "Wallpaper    Landscape";
    if (row == 5) return wm.tiled ? "New windows  Tiled" : "New windows  Floating";
    return "Done";
}

static void menu_row(int app)
{
    int row = desk.height-BAR-165+(app-1)*20;
    rect(6, row, 144, 20, wm.choice == app ? SEA : BLACK);
    if (app == LOGOUT) text(17, row+6, "X", PEACH, 1);
    else tde_icon(app, 10, row+2);
    text(38, row+6, tde_label(app), WHITE, 10);
    if (app == TERMINAL) text(92, row+6, "Alt+Enter", MINT, 9);
    if (app == TDE_SETTINGS) text(111, row+6, "Alt+,", MINT, 5);
}

static void pref_row(int row)
{
    int x = desk.width/2-90, ty = (desk.height-BAR)/2-47+(row-1)*18;
    rect(x+3, ty, 174, 17, wm.choice == row ? SEA : BLACK);
    text(x+10, ty+5, setting(row), WHITE, 25);
    if (row <= 3) {
        rect(x+152, ty+3, 16, 11, row == 1 ? PEACH : row == 2 ? MINT : GOLD);
        if (row == wm.theme+1) glyph(x+158, ty+5, '*', BLACK);
    }
}

void tde_selection(int old)
{
    if (old == wm.choice) return;
    if (wm.mode == TDE_MENU) {
        menu_row(old);
        menu_row(wm.choice);
    } else {
        pref_row(old);
        pref_row(wm.choice);
    }
}

void tde_overlay(void)
{
    int x = desk.width/2-90, y = (desk.height-BAR)/2;
    wm.overlay.right = 0;
    if (wm.mode == TDE_MENU) {
        int top = desk.height-BAR-182;
        panel_box(4, top, 148, 178, "Tria Desktop");
        for (int app = 1; app <= LOGOUT; app++) menu_row(app);
    } else if (wm.mode == TDE_PREFS) {
        panel_box(x, y-66, 180, 132, "Desktop settings");
        for (int row = 1; row <= PREF_COUNT; row++) pref_row(row);
    } else if (wm.mode == QUIT) {
        panel_box(x, y-33, 180, 66, "End TDE session?");
        text(x+7, y-10, "All windows will close.", WHITE, 25);
        rect(x+5, y+6, 82, 20, SEA);
        rect(x+93, y+6, 82, 20, tde_accent());
        text(x+11, y+12, "Esc  Cancel", WHITE, 11);
        text(x+98, y+12, "Enter  Exit", BLACK, 11);
    } else if (wm.message || wm.mode == SIZING) {
        int top = desk.height-BAR-21;
        wm.overlay.left = 4;
        wm.overlay.top = top;
        wm.overlay.right = 179;
        wm.overlay.bottom = top+17;
        rect(4, top, 175, 17, BLACK);
        text(10, top+5, wm.message ? wm.message : "Resize   Arrows / Esc", tde_accent(), 27);
    }
}

/* Match release against the same slot. A modal background consumes clicks. */
int tde_pick(int x, int y)
{
    int bottom = desk.height-BAR, dx = x-desk.width/2+90, dy = y-bottom/2;
    if (wm.mode == QUIT) {
        if (dy >= 6 && dy < 26 && dx >= 93 && dx < 175) return CONFIRM;
        return CANCEL;
    }
    if (wm.mode == TDE_PREFS) {
        if (dx >= 3 && dx < 177 && dy >= -47 && dy < 61)
            return PREF+1+(dy+47)/18;
        return CANCEL;
    }
    if (wm.mode == TDE_MENU) {
        int row = y-bottom+165;
        if (x >= 6 && x < 150 && row >= 0 && row < 160)
            return ITEM+1+row/20;
        return CANCEL;
    }
    if (y >= bottom) {
        if (x < 49) return START;
        if (x >= desk.width-10) return SHOW;
        if (x >= layout_x() && x < layout_x()+40) return TILE;
        if (x >= 52 && desk.count && x < 52+desk.count*task_width())
            return TASK+task_at((x-52)/task_width());
        return 0;
    }
    if (x >= 4 && x < 61 && y >= 10 && (y-10)%tde_pitch() < 32 &&
        (y-10)/tde_pitch() < tde_icons())
        return ITEM+tde_shortcut((y-10)/tde_pitch());
    return 0;
}

static void show_desktop(void)
{
    if (desk.focus >= 0) {
        for (int i = 0; i < WINDOWS; i++)
            wm.peek[i] = wm.owner[i] == wm.ws ? (i == desk.focus ? 2 : 1) : 0;
        while (desk.focus >= 0) wm_minimize();
    } else {
        for (int pass = 1; pass <= 2; pass++)
            for (int i = 0; i < WINDOWS; i++)
                if (wm.peek[i] == pass && wm.owner[i] == MINIMIZED) wm_restore(i);
    }
}

void tde_action(int button)
{
    wm.mode = 0;
    if (button == START) {
        wm.mode = TDE_MENU;
        wm.choice = 1;
    } else if (button == TILE) wm_tile_all();
    else if (button == SHOW) show_desktop();
    else if (button == CONFIRM) desk.i3 = desk.count = 0;
    else if (button >= PREF) {
        int row = button-PREF;
        if (row == PREF_COUNT) return;
        wm.mode = TDE_PREFS;
        wm.choice = row;
        if (row <= 3) wm.theme = row-1;
        else if (row == 4) wm.plain = !wm.plain;
        else if (row == 5) wm_tile_all();
    } else if (button >= ITEM) {
        int app = button-ITEM;
        if (app == LOGOUT) wm.mode = QUIT;
        else if (app == TDE_SETTINGS) {
            wm.mode = TDE_PREFS;
            wm.choice = wm.theme+1;
        } else wm_launch(app);
    } else if (button >= TASK) {
        int id = button-TASK;
        if (id == desk.focus) wm_minimize();
        else wm_restore(id);
    }
}

void tde_input(int key)
{
    int n = wm.mode == TDE_MENU ? LOGOUT : PREF_COUNT;
    if (key == 27) wm.mode = 0;
    else if (key == '\r' || key == '\n' || key == ' ')
        tde_action((wm.mode == TDE_MENU ? ITEM : PREF) + wm.choice);
    else if (key == DOWN || key == '\t') wm.choice = wm.choice%n+1;
    else if (key == UP) wm.choice = (wm.choice+n-2)%n+1;
    else if (key >= '1' && key < '1'+n) wm.choice = key-'0';
    else if (wm.mode == TDE_MENU && key >= 'a' && key <= 'z') {
        for (int i = 1; i <= n; i++)
            if (tde_label(i)[0] == key-32) wm.choice = i;
    }
}

/* Number keys address task buttons here. No hidden i3 workspaces. */
int tde_key(int c, int shift)
{
    int previous = wm.mode;
    wm.mode = 0;
    if (c == 'd' && shift) show_desktop();
    else if (c == 'd') {
        if (previous != TDE_MENU) tde_action(START);
    } else if (c == ',') tde_action(ITEM + TDE_SETTINGS);
    else if (c == 'm') wm_minimize();
    else if (c == 't') wm_tile_all();
    else if (c >= '0' && c <= '9') {
        int id = task_at(c == '0' ? 9 : c-'1');
        if (id >= 0) wm_restore(id);
    } else return 0;
    return 1;
}
