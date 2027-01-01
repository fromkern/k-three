/* SPDX-License-Identifier: EUPL-1.2 */
#include "kwm.h"

int bound(int n, int lo, int hi)
{
    return n < lo ? lo : n > hi ? hi : n;
}

static void geometry(void)
{
    int screen = desk.width - 15;
    int left = bound(desk.split, MIN_W, screen - 7 - MIN_W);
    desk.split = left;
    for (int id = 0; id < 2; id++) {
        View *t = &desk.term[id];
        if (!t->visible)
            continue;
        if (desk.floating && !desk.zoom) {
            t->x = t->fx;
            t->y = t->fy;
            t->w = t->fw;
            t->h = t->fh;
        } else {
            t->x = 7;
            t->y = 24;
            t->h = desk.height - 47;
            if (desk.zoom)
                t->w = screen;
            else if (desk.count == 1)
                t->w = screen - 7 - rail_width();
            else {
                t->w = id ? screen - 7 - left : left;
                if (id)
                    t->x += left + 7;
            }
        }
    }
}

static void open_window(void)
{
    int id = desk.term[0].visible ? 1 : 0;
    View *t = &desk.term[id];
    if (desk.count == 2)
        return;
    tr_memset((char *)t, 0, sizeof(*t));
    t->log = id ? log_b : log_a;
    t->files = id ? &files_b : &files_a;
    tr_memset((char *)t->files, 0, sizeof(*t->files));
    if (desk.count)
        tr_strcpy_checked(t->path, sizeof(t->path), desk.term[desk.focus].path);
    else if (tr_getcwd(t->path, sizeof(t->path)) < 0)
        tr_strcpy_checked(t->path, sizeof(t->path), "/");
    t->visible = 1;
    t->app = TERMINAL;
    t->fx = 13 + id * (desk.width == 324 ? 78 : 110);
    t->fy = 29 + id * 28;
    t->fw = desk.width * 2 / 3;
    t->fh = desk.height - 80;
    t->busy = -1;
    desk.focus = id;
    desk.count++;
    desk.zoom = 0;
    t->welcome = 1;
}

static void close_window(void)
{
    desk.term[desk.focus].visible = 0;
    desk.focus = 1 - desk.focus;
    desk.pressed = desk.zoom = 0;
    desk.count--;
}

static void choose(int app)
{
    View *t = &desk.term[desk.focus];
    t->app = app;
    if (app == FILES)
        browser_open(t);
}

static void resize(View *t, int dx, int dy)
{
    if (desk.zoom)
        return;
    if (desk.floating) {
        t->fw = bound(t->fw + dx, MIN_W, desk.width - 2 - t->fx);
        t->fh = bound(t->fh + dy, MIN_H, desk.height - 17 - t->fy);
    } else if (desk.count == 2)
        desk.split += desk.focus ? -dx : dx;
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

/* Never alter the inherited console flags. Poll a separate open file
 * while the monitor has focus and sleep between attempts. T27 Linux
 * timespec stores two seconds limbs and a nanosecond cell. */
#define REFRESH (-11)
static int event(void)
{
    long start, now, n;
    long delay[3] = { 0, 0, 1000000 };
    char c;
    if (!desk.live || desk.pressed)
        return key();
    start = tr_syscall(__NR_k3_uptime, 0, 0, 0);
    while (start >= 0) {
        n = tr_syscall(__NR_read, desk.live, (long)&c, 1);
        if (n == 1)
            return c;
        if (n != -11 && n != -4)
            return -1;
        now = tr_syscall(__NR_k3_uptime, 0, 0, 0);
        if (now < start)
            break;
        if (now - start >= 40)
            return REFRESH;
        n = tr_syscall(__NR_nanosleep, (long)delay, 0, 0);
        if (n && n != -4)
            break;
    }
    tr_close_input(0, desk.live);
    desk.live = 0;
    return key();
}

static int coordinate(void)
{
    int n = 0;
    for (int i = 0; i < 3; i++) {
        int c = key();
        if (c < '0' || c > '9')
            return -1;
        n = n * 10 + c - '0';
    }
    return n;
}

#define CLOSE 1
#define MOVE 2
#define RESIZE 3
#define DIVIDER 4
#define ZOOM 5
#define BACK 6
#define LAUNCH 100
#define BUTTON 200
#define FILE_ROW 400

static int hit(View *t, int x, int y)
{
    int dx = x - t->x, dy = y - t->y;
    if (dx < 0 || dy < 0 || dx >= t->w || dy >= t->h)
        return 0;
    if (dy < 15) {
        if (dx >= t->w - 17)
            return CLOSE;
        if (dx >= t->w - 32)
            return ZOOM;
        return desk.floating && !desk.zoom ? MOVE : 0;
    }
    if (desk.floating && !desk.zoom && dx >= t->w - 11 && dy >= t->h - 11)
        return RESIZE;
    if (t->app == CALC) {
        int k = calc_hit(t, x, y);
        if (k)
            return BUTTON + k;
    } else if (t->app == FILES) {
        if (dy < 31 && dx < 22)
            return BACK;
        if (!t->files->reading && dy >= 32 && (dy - 32)/13 < t->files->count)
            return FILE_ROW + (dy - 32)/13;
    }
    return 0;
}

static int launcher(int x, int y)
{
    if (y >= 2 && y < 15 && x >= 46 && x < 251)
        return LAUNCH + 1 + (x - 46) / 41;
    return 0;
}

static void mouse(int release)
{
    int x = coordinate(), y = coordinate();
    int pressed = desk.pressed;
    View *t = &desk.term[desk.focus];
    desk.pressed = 0;
    if (x < 0 || x >= desk.width || y < 0 || y >= desk.height)
        return;
    if (release) {
        if (!pressed)
            return;
        if (pressed == MOVE) {
            t->fx = bound(x - desk.grab_x, 0, desk.width - 2 - t->fw);
            t->fy = bound(y - desk.grab_y, 17, desk.height - 17 - t->fh);
        } else if (pressed == RESIZE)
            resize(t, x - desk.grab_x, y - desk.grab_y);
        else if (pressed == DIVIDER)
            desk.split += x - desk.grab_x;
        else if (pressed == launcher(x, y))
            choose(pressed - LAUNCH);
        else if (pressed == hit(t, x, y)) {
            if (pressed == CLOSE)
                close_window();
            else if (pressed == ZOOM)
                desk.zoom = !desk.zoom;
            else if (pressed == BACK)
                browser_key(t, LEFT);
            else if (pressed >= FILE_ROW) {
                t->files->selected = pressed - FILE_ROW;
                browser_key(t, RIGHT);
            } else if (pressed >= BUTTON)
                calc_key(t, pressed - BUTTON);
        }
        return;
    }
    desk.pressed = launcher(x, y);
    if (desk.pressed)
        return;
    desk.grab_x = x;
    desk.grab_y = y;
    if (!desk.zoom && !desk.floating && desk.count == 2 &&
        x >= 7 + desk.split && x < 14 + desk.split && y >= 24 && y < desk.height - 23) {
        desk.pressed = DIVIDER;
        return;
    }
    for (int i = 0; i < (desk.zoom ? 1 : 2); i++) {
        int id = i ? 1 - desk.focus : desk.focus;
        t = &desk.term[id];
        if (t->visible && x >= t->x && x < t->x + t->w &&
            y >= t->y && y < t->y + t->h) {
            desk.focus = id;
            desk.pressed = hit(t, x, y);
            if (desk.pressed == MOVE) {
                desk.grab_x -= t->x;
                desk.grab_y -= t->y;
            }
            break;
        }
    }
}

static int escape_key(void)
{
    int c = key();
    if (c == 'A') return UP;
    if (c == 'B') return DOWN;
    if (c == 'C') return RIGHT;
    if (c == 'D') return LEFT;
    if (c == 'H') return HOME;
    if (c == 'F') return END;
    if ((c == '3' || c == '5' || c == '6') && key() == '~')
        return c == '3' ? DEL : c == '5' ? PAGE_UP : PAGE_DOWN;
    return 0;
}

static void shortcut(View *t, int c)
{
    if (c != 'R')
        desk.pressed = 0;
    if (c == 'q')
        close_window();
    else if (c == 'f') {
        desk.floating = !desk.floating;
        desk.zoom = 0;
    } else if (c == 'z')
        desk.zoom = !desk.zoom;
    else if (c == '\r' || c == '\n')
        open_window();
    else if (c == '\t' && desk.count == 2)
        desk.focus = 1 - desk.focus;
    else if (c == 'M' || c == 'R')
        mouse(c == 'R');
    else if (c >= '1' && c <= '5')
        choose(c - '0');
    else if (c == '-' || c == '+' || c == '=')
        resize(t, c == '-' ? -12 : 12, 0);
    else if (c == 'j' || c == 'k')
        resize(t, 0, c == 'j' ? -9 : 9);
    else if (c == 'r' && t->app == FILES)
        browser_open(t);
}

static void update(void)
{
    View *t = &desk.term[desk.focus];
    geometry();
    if (t->app == MONITOR) {
        if (!desk.live) {
            int fd = tr_open("/dev/console", TR_O_NONBLOCK, 0);
            if (fd > 0)
                desk.live = fd;
        }
        refresh_activity(t);
    } else if (desk.live) {
        tr_close_input(0, desk.live);
        desk.live = 0;
    }
    redraw();
}

int kwm_run(char **envp)
{
    desk.hardware = !tr_hwprobe(&desk.cpu);
    desk.kernel = !tr_uname(&desk.uts);
    desk.split = (desk.width - 22) / 2;
    open_window();
    update();
    while (desk.count && !desk.failed) {
        View *t = &desk.term[desk.focus];
        int c = event();
        if (c == -1)
            break;
        if (c == 27) {
            c = key();
            if (c == '[')
                c = escape_key();
            else if (c != 27) {
                shortcut(t, c);
                c = REFRESH;
            }
        }
        if (c != REFRESH) {
            desk.pressed = 0;
            if (t->app == TERMINAL) {
                if (c == '\r' || c == '\n') {
                    if (!tr_strcmp(t->input, "exit"))
                        close_window();
                    else
                        kwm_command(t, envp);
                    t->length = t->cursor = 0;
                    t->input[0] = 0;
                } else {
                    int scroll = t->scroll;
                    edit(t, c);
                    if (!scroll && !t->scroll) {
                        prompt(t, 1);
                        present();
                        continue;
                    }
                }
            } else if (t->app == CALC)
                calc_key(t, c);
            else if (t->app == FILES)
                browser_key(t, c);
            else if (t->app == MONITOR) {
                int step = c == UP ? -1 : c == DOWN ? 1 : c == PAGE_UP ? -process_rows(t) :
                           c == PAGE_DOWN ? process_rows(t) : 0;
                int max = t->sample.total - process_rows(t);
                t->process_top = c == HOME || max <= 0 ? 0 : bound(t->process_top + step, 0, max);
            }
        }
        if (desk.count)
            update();
    }
    if (desk.live)
        tr_close_input(0, desk.live);
    if (!desk.failed) {
        rect(0, 0, desk.width, desk.height, BLACK);
        present();
    }
    return desk.failed;
}
