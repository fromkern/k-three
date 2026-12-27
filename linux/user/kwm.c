/* SPDX-License-Identifier: EUPL-1.2 */
#include "kwm.h"
#include "kwm_font.h"

#define BLACK 0
#define NAVY 1
#define SEA 4
#define MINT 17
#define WHITE 26
#define GRAY 13
#define CYAN 8
#define GOLD 24
#define PEACH 22

static void flush(void)
{
    if (desk.batch.count && !desk.failed &&
        tr_syscall(__NR_ioctl, desk.fd, K3FB_RECTS, (long)&desk.batch))
        desk.failed = 1;
    desk.batch.count = 0;
}

static void rect(int x, int y, int width, int height, int color)
{
    struct k3fb_rect *r = &desk.batch.rects[desk.batch.count++];
    r->x = x;
    r->y = y;
    r->width = width;
    r->height = height;
    r->color = color;
    if (desk.batch.count == K3FB_MAX_RECTS)
        flush();
}

static void present(void)
{
    flush();
    if (!desk.failed && tr_syscall(__NR_ioctl, desk.fd, K3FB_PRESENT, 0))
        desk.failed = 1;
}

static void glyph(int x, int y, int c, int color)
{
    int col;
    if (c < 32 || c > 126)
        c = '?';
    for (col = 0; col < 5; col++) {
        int bits = kwm_glyphs[c - 32][col];
        int row = 0;
        while (bits) {
            int begin;
            while (bits % 3 == 0) {
                row++;
                bits /= 3;
            }
            begin = row;
            while (bits % 3 == 1) {
                row++;
                bits /= 3;
            }
            rect(x + col, y + begin, 1, row - begin, color);
        }
    }
}

static void text(int x, int y, const char *s, int ink, int limit)
{
    while (*s && limit-- > 0) {
        if (*s != ' ')
            glyph(x, y, *s, ink);
        s++;
        x += 6;
    }
}

static void number(int x, int y, long value, int ink, int limit)
{
    char buf[27];
    if (tr_format_long(value, buf, sizeof(buf)) >= 0)
        text(x, y, buf, ink, limit);
}

static void clock_pair(int x, int n)
{
    glyph(x, 5, '0' + n / 10, WHITE);
    glyph(x + 6, 5, '0' + n % 10, WHITE);
}

static void panel(void)
{
    struct tr_sysinfo sys;
    struct k3_hwprobe_v1 cpu;
    int ok = !tr_sysinfo(&sys);
    int hw = !tr_hwprobe(&cpu);
    int i;
    rect(0, 0, 324, 17, BLACK);
    rect(0, 16, 324, 1, CYAN);
    for (i = 0; i < 3; i++)
        rect(6 + 4*i, 8 - 2*i, 3, 4 + 2*i, i == 0 ? PEACH : i == 1 ? GOLD : CYAN);
    text(23, 5, "KWM", WHITE, 3);
    text(53, 5, desk.floating ? "FLOAT" : "TILE", MINT, 5);
    if (hw) {
        text(101, 5, "CPU T", GRAY, 5);
        number(131, 5, cpu.word_trits, WHITE, 3);
    }
    if (ok && sys.totalram) {
        int used = 100 - (sys.freeram * 100 / sys.totalram);
        text(158, 5, "RAM", GRAY, 3);
        rect(182, 6, 37, 5, SEA);
        if (used >= 3)
            rect(182, 6, used * 37 / 100, 5, GOLD);
        number(225, 5, used, WHITE, 3);
        glyph(244, 5, '%', GRAY);
        clock_pair(270, sys.uptime / 3600 % 100);
        glyph(282, 5, ':', GRAY);
        clock_pair(288, sys.uptime / 60 % 60);
        glyph(300, 5, ':', GRAY);
        clock_pair(306, sys.uptime % 60);
    }
    rect(0, 201, 324, 15, BLACK);
    text(6, 205, "ALT", GOLD, 3);
    text(32, 205, "ENTER New   TAB Focus   F Layout   Q Close", WHITE, 48);
    if (desk.count == 1 && !desk.floating) {
        struct tr_utsname name;
        rect(217, 26, 101, 169, BLACK);
        rect(215, 24, 101, 169, NAVY);
        rect(215, 24, 101, 15, MINT);
        text(223, 28, "SYSTEM", BLACK, 6);
        if (!tr_uname(&name)) {
            text(223, 50, name.sysname, WHITE, 14);
            text(223, 61, name.release, CYAN, 14);
        }
        if (hw) {
            text(223, 79, "PAGE CELLS", GRAY, 10);
            number(223, 90, cpu.page_cells, WHITE, 10);
        }
        if (ok) {
            text(223, 108, "TASKS", GRAY, 5);
            number(223, 119, sys.procs, WHITE, 10);
        }
        text(223, 137, "RGB / 27", GRAY, 8);
        for (i = 0; i < 27; i++)
            rect(223 + (i % 9)*9, 150 + (i / 9)*10, 8, 9, i);
    }
}

static void prompt(struct terminal_window *t, int active)
{
    int x = t->x + 7, y = t->y + t->h - 14;
    int width = (t->w - 14)/6 - 3;
    int start = t->length > width ? t->length - width : 0;
    rect(x, y, t->w - 14, 8, BLACK);
    glyph(x, y, '$', CYAN);
    text(x + 12, y, t->input + start, WHITE, width);
    if (active)
        rect(x + 12 + (t->length - start)*6, y, 5, 8, GOLD);
}

static void window(int id)
{
    struct terminal_window *t = &desk.term[id];
    int active = id == desk.focus;
    int x = t->x, y = t->y, w = t->w, h = t->h;
    int color = active ? CYAN : GRAY;
    int i, offset = 0, cols = (w - 14) / 6;
    if (!t->visible)
        return;
    rect(x + 2, y + 2, w, h, BLACK);
    rect(x, y, w, h, color);
    rect(x + 1, y + 15, w - 2, h - 16, BLACK);
    text(x + 6, y + 4, id ? "02" : "01", BLACK, 2);
    text(x + 25, y + 4, t->path, BLACK, (w - 46) / 6);
    glyph(x + w - 12, y + 4, 'x', BLACK);
    prompt(t, active);
    /* Wrap the original history again after a tile change. */
    for (i = 1; i < LINES && offset < (h - 36)/9; i++) {
        char *line = t->lines[(t->row + LINES - i) % LINES];
        int len = tr_strlen(line);
        int begin = len ? (len - 1) / cols * cols : 0;
        while (begin >= 0 && offset < (h - 36)/9) {
            int ink = line[0] == '$' ? MINT : WHITE;
            text(x + 7, y + h - 25 - offset*9, line + begin, ink, cols);
            offset++;
            begin -= cols;
        }
    }
}

static void redraw(void)
{
    int i;
    rect(0, 0, 324, 216, SEA);
    for (i = 0; i < 2; i++) {
        struct terminal_window *t = &desk.term[i];
        if (!desk.floating) {
            t->x = desk.count == 1 || !i ? 7 : 165;
            t->y = 24;
            t->w = desk.count == 1 ? 201 : 151;
            t->h = 169;
        }
    }
    panel();
    window(1 - desk.focus);
    window(desk.focus);
    present();
}

static void layout(int floating)
{
    int i;
    desk.floating = floating;
    desk.pressed = 0;
    if (floating) {
        for (i = 0; i < 2; i++) {
            struct terminal_window *t = &desk.term[i];
            t->x = 13 + i * 78;
            t->y = 29 + i * 28;
            t->w = 216;
            t->h = 132;
        }
    }
}

static void open_window(void)
{
    int id = desk.term[0].visible ? 1 : 0;
    struct terminal_window *t = &desk.term[id];
    if (desk.count == 2)
        return;
    tr_memset((char *)t, 0, sizeof(*t));
    if (desk.count)
        tr_strcpy_checked(t->path, sizeof(t->path), desk.term[desk.focus].path);
    else if (tr_getcwd(t->path, sizeof(t->path)) < 0)
        tr_strcpy_checked(t->path, sizeof(t->path), "/");
    t->visible = 1;
    desk.focus = id;
    desk.count++;
    kwm_print(t, "K-THREE / terminal\nType help for commands.\n");
    if (desk.floating)
        layout(1);
}

static void close_window(void)
{
    desk.term[desk.focus].visible = 0;
    desk.focus = 1 - desk.focus;
    desk.pressed = 0;
    desk.count--;
}

static int key(void)
{
    char c;
    long n;
    do {
        n = tr_syscall(__NR_read, 0, (long)&c, 1);
    } while (n == -4);
    return n == 1 ? c : -1;
}

static int coordinate(void)
{
    int i, n = 0;
    for (i = 0; i < 3; i++) {
        int c = key();
        if (c < '0' || c > '9')
            return -1;
        n = 10*n + c - '0';
    }
    return n;
}

static int close_hit(struct terminal_window *t, int x, int y)
{
    return x >= t->x + t->w - 17 && x < t->x + t->w &&
           y >= t->y && y < t->y + 15;
}

static void mouse(int release)
{
    int x = coordinate(), y = coordinate(), i;
    int pressed = desk.pressed;
    desk.pressed = 0;
    if (x < 0 || x >= 324 || y < 0 || y >= 216)
        return;
    if (release) {
        struct terminal_window *t = &desk.term[desk.focus];
        /* Consume the entire click before returning the UART to ksh. */
        if (pressed == -1 && close_hit(t, x, y))
            close_window();
        else if (pressed == 1) {
            int nx = x - desk.grab_x;
            int ny = y - desk.grab_y;
            t->x = nx < 0 ? 0 : nx > 322 - t->w ? 322 - t->w : nx;
            t->y = ny < 17 ? 17 : ny > 199 - t->h ? 199 - t->h : ny;
        }
        return;
    }
    for (i = 0; i < 2; i++) {
        int id = i ? 1 - desk.focus : desk.focus;
        struct terminal_window *t = &desk.term[id];
        if (t->visible && x >= t->x && x < t->x + t->w &&
            y >= t->y && y < t->y + t->h) {
            desk.focus = id;
            if (y < t->y + 15) {
                if (close_hit(t, x, y))
                    desk.pressed = -1;
                else if (desk.floating) {
                    desk.pressed = 1;
                    desk.grab_x = x - t->x;
                    desk.grab_y = y - t->y;
                }
            }
            break;
        }
    }
}

int kwm_run(char **envp)
{
    open_window();
    redraw();
    while (desk.count && !desk.failed) {
        struct terminal_window *t = &desk.term[desk.focus];
        int c = key();
        if (c < 0)
            break;
        if (c == 27) {
            c = key();
            if (c != 'R')
                desk.pressed = 0;
            if (c == 'q')
                close_window();
            else if (c == 'f')
                layout(!desk.floating);
            else if (c == '\r' || c == '\n')
                open_window();
            else if (c == '\t' && desk.count == 2)
                desk.focus = 1 - desk.focus;
            else if (c == 'M' || c == 'R')
                mouse(c == 'R');
            else if (c != 'r')
                continue;
        } else if (c == '\r' || c == '\n') {
            if (!tr_strcmp(t->input, "exit"))
                close_window();
            else
                kwm_command(t, envp);
            t->length = 0;
            t->input[0] = 0;
        } else {
            if ((c == 8 || c == 127) && t->length)
                t->length--;
            else if (c >= 32 && c <= 126 && t->length < INPUT - 1)
                t->input[t->length++] = c;
            else
                continue;
            t->input[t->length] = 0;
            prompt(t, 1);
            present();
            continue;
        }
        if (desk.count)
            redraw();
    }
    if (!desk.failed) {
        rect(0, 0, 324, 216, BLACK);
        present();
    }
    return desk.failed;
}
