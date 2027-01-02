/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef KWM_H
#define KWM_H
#include <asm/k3_fb.h>
#include <asm/k3_process.h>
#include <asm/k3_activity.h>
#include "trklibc.h"
#include "trlinux.h"
#include "kweb.h"

#define BLACK 0
#define NAVY 1
#define SEA 4
#define MINT 17
#define WHITE 26
#define GRAY 13
#define CYAN 8
#define GOLD 24
#define PEACH 22
#define ICE 14

#define INPUT 96
#define HISTORY 9
#define SCROLL 6561
#define LOG_WORDS ((SCROLL + 3) / 4)
#define APP_SLOTS 3
#define FILE_ROWS 12
#define PREVIEW 1458
#define TERMINAL 1
#define MONITOR 2
#define FILES 3
#define CALC 4
#define ABOUT 5
#define KWEB 6
#define MIN_W 140
#define MIN_H 136

struct browser {
    char path[256], names[FILE_ROWS][256], preview[PREVIEW + 1];
    int types[FILE_ROWS];
    int first, count, more, selected, reading, scroll, truncated;
    const char *error;
};
struct calculator {
    long value, left;
    int op, fresh, ternary, error;
};
struct terminal_window {
    int visible, app, x, y, w, h;
    int fx, fy, fw, fh;
    char path[256];
    long *log;
    int painted_rows;
    int head, used, scroll, length, cursor;
    char input[INPUT], draft[INPUT], history[HISTORY][INPUT];
    int saved, recall, next, welcome;
    struct browser *files;
    struct web_page *web;
    struct calculator calc;
    int process_top, activity, busy, user;
    struct k3_activity sample;
};
typedef struct terminal_window View;
#include "kwm_i3.h"
struct desktop {
    int width, height, fd, failed, focus, floating, count, zoom, split;
    int pressed, grab_x, grab_y;
    struct k3fb_batch batch;
    struct k3fb_stamps stamps;
    View *term;
    int i3, tde;
    char **envp;
    struct tr_sysinfo sys;
    struct k3_hwprobe_v1 cpu;
    struct tr_utsname uts;
    int memory, hardware, kernel;
    int used_percent, live;
};
/* k3cc orders .bss by first declaration. Keep desk first for T27X. */
extern struct desktop desk;
extern struct manager wm;
extern View windows[];
extern long logs[][LOG_WORDS];
extern struct browser folders[];
extern struct web_page pages[];
extern int web_cells[][WEB_TEXT];
extern char web_source[];

int bound(int n, int lo, int hi);
void rect(int x, int y, int w, int h, int color);
void glyph(int x, int y, int c, int ink);
void large(int x, int y, const char *s, int ink, int scale);
void text(int x, int y, const char *s, int ink, int limit);
void number(int x, int y, long value, int ink, int limit);
void meter(int x, int y, int w, int value, int color);
void uptime(int x, int y);
void present(void);
void redraw(void);
int rail_width(void);
void prompt(View *t, int active);
void prompt_edit(View *t, int cursor, int length);
void terminal_draw(View *t, int active);
void kwm_command(View *t, char **envp);
int kwm_log_cell(View *t, int position);
int wm_reserve(View *t, int app);
void kwm_print(View *t, const char *s);
void edit(View *t, int key);
void browser_open(View *t);
void browser_key(View *t, int key);
void browser_draw(View *t);
void calc_draw(View *t);
void calc_refresh(View *t, int previous_base);
void calc_key(View *t, int key);
int calc_hit(View *t, int x, int y);
void refresh_activity(View *t);
int process_rows(View *t);
int percent(long part, long total);
void monitor_draw(View *t);
void about_draw(View *t);
int kwm_run(char **envp, const char *page);
int kwm_download(View *t, char *url);
void web_open(View *t, const char *address);
void web_key(View *t, int key);
void web_draw(View *t);
void web_address(View *t);
int web_hit(View *t, int x, int y);
void web_click(View *t, int hit);
int web_file(const char *name);

/* Negative codes are private to the guest's UART decoder. */
#define UP (-2)
#define DOWN (-3)
#define LEFT (-4)
#define RIGHT (-5)
#define PAGE_UP (-6)
#define PAGE_DOWN (-7)
#define HOME (-8)
#define END (-9)
#define DEL (-10)
#endif
