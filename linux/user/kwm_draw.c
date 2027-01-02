/* SPDX-License-Identifier: EUPL-1.2 */
#include "kwm.h"
#include "kwm_font.h"

/* Within each surface, paint fills first and then its transparent ink.
 * Flush a complete layer before overlapping it. Present exactly once. */
void wm_flush(void)
{
    if (desk.batch.count && !desk.failed &&
        tr_syscall(__NR_ioctl, desk.fd, K3FB_RECTS, (long)&desk.batch))
        desk.failed = 1;
    desk.batch.count = 0;
    if (desk.stamps.count && !desk.failed &&
        tr_syscall(__NR_ioctl, desk.fd, K3FB_STAMPS, (long)&desk.stamps))
        desk.failed = 1;
    desk.stamps.count = 0;
}

void rect(int x, int y, int w, int h, int color)
{
    if (wm.clipping) {
        struct bounds *b = &wm.damage;
        if (x >= b->right || y >= b->bottom || x+w <= b->left || y+h <= b->top)
            return;
        if (x < b->left) {
            w -= b->left-x;
            x = b->left;
        }
        if (y < b->top) {
            h -= b->top-y;
            y = b->top;
        }
        if (x+w > b->right) w = b->right-x;
        if (y+h > b->bottom) h = b->bottom-y;
    }
    struct k3fb_rect *r = &desk.batch.rects[desk.batch.count++];
    r->x = x;
    r->y = y;
    r->width = w;
    r->height = h;
    r->color = color;
    if (desk.batch.count == K3FB_MAX_RECTS)
        wm_flush();
}

void glyph(int x, int y, int c, int ink)
{
    struct k3fb_stamp *s = &desk.stamps.items[desk.stamps.count++];
    if (c < 32 || c > 126)
        c = '?';
    s->x = x;
    s->y = y;
    s->color = ink;
    s->first = kwm_glyphs[c - 32][0];
    s->last = kwm_glyphs[c - 32][1];
    if (desk.stamps.count == K3FB_MAX_RECTS)
        wm_flush();
}

/* Enlarged labels use the same guest font as the shell, with integral
 * runs. No antialiasing or interpolation across the RGB trit palette. */
void large(int x, int y, const char *s, int ink, int scale)
{
    while (*s) {
        int c = *s++ - 32;
        if (c < 0 || c >= 95)
            c = '?' - 32;
        for (int i = 0; i < 2; i++) {
            long digits = kwm_glyphs[c][i];
            for (int col = 0; col < (i ? 2 : 3); col++) {
                int mask = digits % 2187;
                int row = 0;
                digits /= 2187;
                while (mask) {
                    int start;
                    while (mask % 3 == 0) {
                        row++;
                        mask /= 3;
                    }
                    start = row;
                    while (mask % 3) {
                        row++;
                        mask /= 3;
                    }
                    rect(x, y + start*scale, scale, (row - start)*scale, ink);
                }
                x += scale;
            }
        }
        x += scale;
    }
}

void text(int x, int y, const char *s, int ink, int limit)
{
    while (*s && limit-- > 0) {
        if (*s != ' ')
            glyph(x, y, *s, ink);
        s++;
        x += 6;
    }
}

void number(int x, int y, long value, int ink, int limit)
{
    char buf[27];
    if (tr_format_long(value, buf, sizeof(buf)) >= 0)
        text(x, y, buf, ink, limit);
}

void meter(int x, int y, int w, int value, int color)
{
    rect(x, y, w, 5, SEA);
    if (value)
        rect(x, y, bound(value*w/100, 1, w), 5, color);
}

static void pair(int x, int y, int n)
{
    glyph(x, y, '0' + n/10, WHITE);
    glyph(x + 6, y, '0' + n%10, WHITE);
}

void uptime(int x, int y)
{
    pair(x, y, desk.sys.uptime / 3600 % 100);
    glyph(x + 12, y, ':', GRAY);
    pair(x + 18, y, desk.sys.uptime / 60 % 60);
    glyph(x + 30, y, ':', GRAY);
    pair(x + 36, y, desk.sys.uptime % 60);
}

const char *wm_name(int app)
{
    if (app == TERMINAL) return "Term";
    if (app == MONITOR) return "Stats";
    if (app == FILES) return "Files";
    if (app == CALC) return "Calc";
    if (app == KWEB) return "KWeb";
    return "About";
}

static const char *hint(int app)
{
    if (app == MONITOR) return "Up/Dn tasks   F5 sample";
    if (app == FILES) return "Enter open   Left back";
    if (app == CALC) return "B base  s sign  C clear";
    if (app == KWEB) return "L URL  Tab link  < Back";
    if (app == ABOUT) return "F1 return to terminal";
    return "Up history   PgUp log";
}

static void panel(void)
{
    int w = desk.width, by = desk.height - 15;
    int app = desk.term[desk.focus].app;
    rect(0, 0, w, 17, BLACK);
    rect(0, 16, w, 1, MINT);
    for (int i = 0; i < 3; i++)
        rect(6 + 4*i, 8 - 2*i, 3, 4 + 2*i, i == 0 ? PEACH : i == 1 ? GOLD : CYAN);
    text(22, 5, "KWM", WHITE, 3);
    for (int i = 1; i <= KWEB; i++) {
        int x = 46 + (i-1)*36;
        if (app == i)
            rect(x, 2, 35, 13, MINT);
        text(x + 3, 5, wm_name(i), app == i ? BLACK : WHITE, 5);
    }
    if (w >= 450) {
        text(267, 5, desk.zoom ? "ZOOM" : desk.floating ? "FLOAT" : "TILE", GOLD, 5);
        if (desk.memory) {
            text(316, 5, "RAM", GRAY, 3);
            meter(341, 6, 39, desk.used_percent, GOLD);
            number(386, 5, desk.used_percent, WHITE, 3);
            glyph(406, 5, '%', GRAY);
        }
    }
    if (desk.memory)
        uptime(w - 55, 5);
    rect(0, by, w, 15, BLACK);
    text(7, by + 4, hint(app), GOLD, 23);
    if (w >= 450)
        text(160, by + 4, "Alt+1..6 apps    F11 zoom", MINT, 26);
    text(w - 169, by + 4, "F2 New F3 Next F4 Mode F6 X", WHITE, 27);
}

/* Three interlocking trits, drawn entirely with device fills. */
static void mark(int x, int y)
{
    for (int i = 0; i < 3; i++) {
        int bx = x + i*21, by = y + (2 - i)*6;
        int color = i == 0 ? PEACH : i == 1 ? GOLD : CYAN;
        for (int j = 0; j < 5; j++) {
            rect(bx + j*2, by + 4 - j, 2, 16, color);
            rect(bx + 10 + j*2, by + j, 2, 16, color);
        }
        rect(bx, by + 20, 20, 2, GRAY);
        glyph(bx + 7, by + 7, i == 0 ? '-' : i == 1 ? '0' : '+', BLACK);
    }
}

int rail_width(void)
{
    return desk.width == 324 ? 101 : 125;
}

static void rail(void)
{
    int w = rail_width(), x = desk.width - 8 - w, y = 24;
    int h = desk.height - 47, mid = x + w/2;
    rect(x + 2, y + 2, w, h, BLACK);
    rect(x, y, w, h, BLACK);
    rect(x, y, w, 1, MINT);
    mark(mid - 31, y + 10);
    text(mid - 21, y + 52, "K-THREE", WHITE, 7);
    if (desk.kernel) {
        text(x + 8, y + 69, desk.uts.sysname, MINT, 6);
        text(x + 48, y + 69, desk.uts.release, WHITE, (w - 50)/6);
    }
    if (desk.hardware) {
        text(x + 8, y + 81, "CPU  T", GRAY, 6);
        number(x + 45, y + 81, desk.cpu.word_trits, CYAN, 3);
    }
    if (desk.memory) {
        text(x + 8, y + 93, "RAM", GRAY, 3);
        meter(x + 31, y + 94, w - 67, desk.used_percent, GOLD);
        number(x + w - 32, y + 93, desk.used_percent, WHITE, 3);
        glyph(x + w - 13, y + 93, '%', GRAY);
    }
    if (h > 220) {
        rect(x + 8, y + 112, w - 16, 1, SEA);
        text(x + 8, y + 125, "QUICK KEYS", GOLD, 10);
        for (int i = 1; i <= KWEB; i++) {
            text(x + 8, y + 128 + 14*i, "Alt", GRAY, 3);
            number(x + 32, y + 128 + 14*i, i, CYAN, 1);
            text(x + 55, y + 128 + 14*i, wm_name(i), WHITE, 5);
        }
    }
    text(x + 8, y + h - 56, "RGB / 27", GRAY, 8);
    for (int i = 0; i < 27; i++)
        rect(mid - 40 + (i%9)*9, y + h - 41 + (i/9)*11, 8, 10, i);
}

void wm_window(int id)
{
    View *t = &desk.term[id];
    int active = id == desk.focus;
    int x = t->x, y = t->y, w = t->w, h = t->h;
    int color = active ? CYAN : GRAY;
    int cols = (w - 96) / 6;
    if (!t->visible)
        return;
    if (desk.i3) {
        if (!wm.space[wm.ws].full) {
            int ink = active ? (desk.tde ? BLACK : WHITE) : GRAY;
            rect(x, y, w, h, active ? (desk.tde ? tde_accent() : SEA) : GRAY);
            if (!active) rect(x+1, y+1, w-2, 14, BLACK);
            rect(x+1, y+15, w-2, h-16, BLACK);
            text(x+6, y+4, wm_name(t->app), ink, 5);
            const char *label = t->app == KWEB ? t->web->title :
                                t->app == TERMINAL ? t->path :
                                t->app == FILES ? t->files->path : "";
            text(x+44, y+4, label, ink, (w-(desk.tde ? 93 : 78))/6);
            if (desk.tde) glyph(x+w-42, y+4, '_', ink);
            glyph(x+w-27, y+4, desk.tde && desk.zoom ? '-' : '+', ink);
            glyph(x+w-12, y+4, 'x', ink);
            if (wm.floating[id] && !desk.zoom) {
                rect(x+w-8, y+h-3, 6, 1, ink);
                rect(x+w-3, y+h-8, 1, 6, ink);
            }
        }
    } else {
        rect(x + 2, y + 2, w, h, BLACK);
        rect(x, y, w, h, color);
        rect(x + 1, y + 15, w - 2, h - 16, BLACK);
        text(x + 6, y + 4, id ? "02" : "01", BLACK, 2);
        text(x + 24, y + 4, wm_name(t->app), BLACK, 5);
        if (t->app == KWEB)
            text(x + 60, y + 4, t->web->title, BLACK, cols);
        if (t->app == TERMINAL) {
            int len = tr_strlen(t->path);
            text(x + 60, y + 4, t->path + (len > cols ? len - cols : 0), BLACK, cols);
        }
        glyph(x + w - 27, y + 4, desk.zoom ? '-' : '+', BLACK);
        glyph(x + w - 12, y + 4, 'x', BLACK);
        if (desk.floating && !desk.zoom) {
            for (int i = 0; i < 3; i++)
                rect(x + w - 4 - i*2, y + h - 4, 1, 2, color);
            rect(x + w - 4, y + h - 8, 1, 4, color);
        }
    }
    if (t->app == TERMINAL)
        terminal_draw(t, active);
    else if (t->app == MONITOR)
        monitor_draw(t);
    else if (t->app == FILES)
        browser_draw(t);
    else if (t->app == CALC)
        calc_draw(t);
    else if (t->app == KWEB)
        web_draw(t);
    else
        about_draw(t);
    wm_flush();
}

void present(void)
{
    wm_flush();
    if (!desk.failed && tr_syscall(__NR_ioctl, desk.fd, K3FB_PRESENT, 0))
        desk.failed = 1;
}

void redraw(void)
{
    desk.memory = !tr_sysinfo(&desk.sys) && desk.sys.totalram && desk.sys.freeram <= desk.sys.totalram;
    if (desk.memory)
        desk.used_percent = percent(desk.sys.totalram - desk.sys.freeram, desk.sys.totalram);
    if (desk.i3) {
        wm_paint();
        present();
        return;
    }
    rect(0, 0, desk.width, desk.height, SEA);
    panel();
    if (!desk.floating && !desk.zoom && desk.count == 1)
        rail();
    wm_flush();
    if (!desk.zoom)
        wm_window(1 - desk.focus);
    wm_window(desk.focus);
    present();
}
