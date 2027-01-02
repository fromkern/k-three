/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef KWM_I3_H
#define KWM_I3_H

#define WINDOWS 10
#define WORKSPACES 10
#define NODES (WINDOWS * 2)
#define HORIZONTAL 1
#define VERTICAL 2
#define TABBED 3
#define STACKING 4
#define BAR 16
#define GAP 3
#define MENU 1
#define SIZING 2
#define QUIT 3
#define TDE_MENU 4
#define TDE_PREFS 5
#define MINIMIZED (-2)

/* Leaves are window indices. Other nodes store ordered children. Only
 * tiled leaves have parents. Floating windows share the workspace MRU. */
struct container {
    int parent, weight;
    int child[WINDOWS], count, current, mode, shown;
    int x, y, w, h, minw, minh, headers;
};
struct workspace {
    int root, focus, full, split;
};
struct bounds {
    int left, top, right, bottom;
};
struct manager {
    struct container node[NODES];
    struct workspace space[WORKSPACES];
    int ws, owner[WINDOWS], floating[WINDOWS], order[WINDOWS], painted[WINDOWS];
    int stack[WINDOWS], layers;
    int mode, choice, grab, adjacent, length;
    char input[INPUT], home[256];
    const char *message;
    int tiled, theme, plain, peek[WINDOWS];
    /* Retain geometry only. Pixels stay in the guest framebuffer. */
    struct bounds old[WINDOWS], overlay, damage;
    int background, clipping;
};

void wm_init(const char *home);
void wm_layout(void);
void wm_paint(void);
void wm_close(void);
void wm_key(int key, int shift);
void wm_input(int key);
void wm_pointer(int x, int y, int release);
void wm_focus(int id);
int wm_new(void);
int wm_launch(int app);
int wm_direction(int key);
int wm_target(int node);
void wm_drag(int parent, int left, int delta);
void wm_resize(int dx, int dy);
void wm_float(void);
void wm_cycle(void);
void wm_toggle_full(void);
void wm_minimize(void);
void wm_restore(int id);
void wm_tile_all(void);
void wm_choose(int app);
void wm_prepare(int id, const char *path);
void wm_window(int id);
void wm_flush(void);
int wm_hit(View *t, int x, int y);
void wm_action(View *t, int pressed);
const char *wm_name(int app);

#define CLOSE 1
#define MOVE 2
#define RESIZE 3
#define DIVIDER 4
#define ZOOM 5
#define BACK 6
#define MINIMIZE 7
#define LAUNCH 100
#define BUTTON 200
#define FILE_ROW 400
#define WEB_ACTION 500

/* The desktop uses the same guest tree, surfaces and event stream. */
#define TDE_BUTTON 800
#define TDE_SETTINGS 7
int tde_icons(void);
int tde_pitch(void);
int tde_shortcut(int index);
const char *tde_label(int app);
void tde_icon(int app, int x, int y);
void tde_desktop(void);
void tde_panel(void);
void tde_overlay(void);
void tde_selection(int old);
int tde_key(int key, int shift);
void tde_input(int key);
int tde_pick(int x, int y);
void tde_action(int button);
int tde_accent(void);
#endif
