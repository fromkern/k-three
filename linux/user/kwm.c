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

void wm_prepare(int id, const char *path)
{
    View *t = &desk.term[id];
    tr_memset((char *)t, 0, sizeof(*t));
    t->log = logs[id];
    tr_strcpy_checked(t->path, sizeof(t->path), path);
    t->visible = 1;
    t->app = TERMINAL;
    t->fx = 13 + id * (desk.width == 324 ? 78 : 110);
    t->fy = 29 + id * 28;
    t->fw = desk.width * 2 / 3;
    t->fh = desk.height - 80;
    t->busy = -1;
    t->welcome = 1;
}

static void open_window(void)
{
    int id = desk.term[0].visible ? 1 : 0;
    if (desk.count == 2) return;
    wm_prepare(id, desk.count ? desk.term[desk.focus].path : wm.home);
    desk.focus = id;
    desk.count++;
    desk.zoom = 0;
}

static void close_window(void)
{
    desk.term[desk.focus].visible = 0;
    desk.focus = 1 - desk.focus;
    desk.pressed = desk.zoom = 0;
    desk.count--;
}

/* Avoid copying a full browser and directory cache per terminal on
 * every NOMMU fork. A live window retains its slots across app changes.
 * A null view checks capacity before creating a new window. */
int wm_reserve(View *t, int app)
{
    if (app != FILES && app != KWEB) return 1;
    if (t && (app == FILES ? t->files != 0 : t->web != 0)) return 1;
    for (int i = 0; i < APP_SLOTS; i++) {
        int used = 0;
        for (int j = 0; j < WINDOWS; j++) {
            View *other = &desk.term[j];
            if (other->visible && (app == FILES ? other->files == &folders[i] :
                                   other->web == &pages[i])) used = 1;
        }
        if (used) continue;
        if (!t) return 1;
        if (app == FILES) {
            t->files = &folders[i];
            tr_memset((char *)t->files, 0, sizeof(*t->files));
        } else {
            t->web = &pages[i];
            tr_memset((char *)t->web, 0, sizeof(*t->web));
            t->web->cells = web_cells[i];
            t->web->selected = -1;
        }
        return 1;
    }
    wm.message = app == FILES ? "Files limit reached" : "KWeb limit reached";
    return 0;
}

int wm_launch(int app)
{
    if (!wm_reserve(0, app) || !wm_new()) return 0;
    wm_choose(app);
    return 1;
}

void wm_choose(int app)
{
    View *t = &desk.term[desk.focus];
    if (!wm_reserve(t, app)) return;
    t->app = app;
    if (app == FILES)
        browser_open(t);
    else if (app == KWEB && !t->web->address[0])
        web_open(t, WEB_HOME);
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

int wm_hit(View *t, int x, int y)
{
    int dx = x - t->x, dy = y - t->y;
    if (dx < 0 || dy < 0 || dx >= t->w || dy >= t->h)
        return 0;
    int floating = desk.i3 ? wm.floating[desk.focus] && !desk.zoom &&
                            !wm.space[wm.ws].full : desk.floating && !desk.zoom;
    if (dy < 15) {
        if (dx >= t->w - 17)
            return CLOSE;
        if (dx >= t->w - 32)
            return ZOOM;
        if (desk.tde && dx >= t->w - 47)
            return MINIMIZE;
        return floating ? MOVE : 0;
    }
    if (floating && dx >= t->w - 11 && dy >= t->h - 11)
        return RESIZE;
    if (t->app == KWEB) {
        int action = web_hit(t, dx, dy);
        return action ? WEB_ACTION + action : 0;
    }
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
    if (y >= 2 && y < 15 && x >= 46 && x < 46 + KWEB * 36)
        return LAUNCH + 1 + (x - 46) / 36;
    return 0;
}

void wm_action(View *t, int pressed)
{
    if (pressed == CLOSE) {
        if (desk.i3) wm_close();
        else close_window();
    } else if (pressed == MINIMIZE) {
        wm_minimize();
    } else if (pressed == ZOOM) {
        if (desk.i3 && !desk.tde) wm_toggle_full();
        else desk.zoom = !desk.zoom;
    } else if (pressed == BACK)
        browser_key(t, LEFT);
    else if (pressed >= WEB_ACTION)
        web_click(t, pressed - WEB_ACTION);
    else if (pressed >= FILE_ROW) {
        t->files->selected = pressed - FILE_ROW;
        browser_key(t, RIGHT);
    } else if (pressed >= BUTTON)
        calc_key(t, pressed - BUTTON);
}

static void mouse(int release)
{
    int x = coordinate(), y = coordinate();
    int pressed = desk.pressed;
    if (desk.i3) {
        wm_pointer(x, y, release);
        return;
    }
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
            wm_choose(pressed - LAUNCH);
        else if (pressed == wm_hit(t, x, y)) {
            wm_action(t, pressed);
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
            desk.pressed = wm_hit(t, x, y);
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
    if (c == '!' || c == '^') {
        int shift = c == '^';
        c = key();
        if (desk.i3) {
            if (c == 'A') c = UP;
            else if (c == 'B') c = DOWN;
            else if (c == 'C') c = RIGHT;
            else if (c == 'D') c = LEFT;
            if (desk.tde && tde_key(c, shift)) return;
            wm_key(c, shift);
            return;
        }
    }
    if (desk.i3) {
        if (c == 'M' || c == 'R') mouse(c == 'R');
        else if (desk.tde && c == 'q' && !t) wm.mode = QUIT;
        else if (c == 'q') {
            wm_close();
            if (!desk.count && !desk.tde) desk.i3 = 0;
        } else if (c == 'f') wm_float();
        else if (c == 'z') wm_toggle_full();
        else if (c >= '1' && c <= '6') {
            if (t) wm_choose(c-'0');
            else wm_launch(c-'0');
        } else if (c == 'r' && t) {
            if (t->app == FILES) browser_open(t);
            if (t->app == KWEB) {
                t->web->editing = 0;
                web_key(t, 'r');
            }
        } else if (!desk.tde || !tde_key(c, 0)) wm_key(c, 0);
        return;
    }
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
    else if (c >= '1' && c <= '6')
        wm_choose(c - '0');
    else if (c == '-' || c == '+' || c == '=')
        resize(t, c == '-' ? -12 : 12, 0);
    else if (c == 'j' || c == 'k')
        resize(t, 0, c == 'j' ? -9 : 9);
    else if (c == 'r' && t->app == KWEB) {
        t->web->editing = 0;
        web_key(t, 'r');
    } else if (c == 'r' && t->app == FILES)
        browser_open(t);
}

static void update(void)
{
    View *t = desk.focus >= 0 ? &desk.term[desk.focus] : 0;
    if (desk.i3) wm_layout();
    else geometry();
    if (t && t->app == MONITOR && !wm.mode) {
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

int kwm_run(char **envp, const char *page)
{
    desk.envp = envp;
    desk.hardware = !tr_hwprobe(&desk.cpu);
    desk.kernel = !tr_uname(&desk.uts);
    desk.split = (desk.width - 22) / 2;
    desk.term = windows;
    char home[256];
    if (tr_getcwd(home, sizeof(home)) < 0)
        tr_strcpy_checked(home, sizeof(home), "/");
    tr_strcpy_checked(wm.home, sizeof(wm.home), home);
    if (desk.i3) {
        wm_init(home);
        if (!desk.tde) wm_new();
    } else {
        open_window();
        geometry();
    }
    if (page) web_open(&desk.term[desk.focus], page);
    update();
    while ((desk.count || desk.i3) && !desk.failed) {
        View *t = desk.focus < 0 ? 0 : &desk.term[desk.focus];
        int exposed = t && !wm.mode && !wm.message &&
                      (!desk.i3 || (wm.layers && wm.stack[wm.layers-1] == desk.focus));
        int old_base = t ? t->calc.ternary : 0;
        wm.message = 0;
        int c = event();
        if (c == -1)
            break;
        if (c == 27) {
            c = key();
            if (c == '[')
                c = escape_key();
            else if (c != 27) {
                int focus = desk.focus, pressed = desk.pressed;
                shortcut(t, c);
                if (desk.tde && c == 'M' && focus == desk.focus &&
                    !wm.message && (!wm.overlay.right || wm.mode) &&
                    (!t || t->app != MONITOR)) {
                    /* Press just arms the action. Acknowledge the input
                     * without repainting identical pixels under the grab. */
                    present();
                    continue;
                }
                if (desk.tde && c == 'R' && exposed && pressed >= BUTTON &&
                    pressed < FILE_ROW && t->app == CALC) {
                    calc_refresh(t, old_base);
                    present();
                    continue;
                }
                c = REFRESH;
            }
        }
        if (c != REFRESH) {
            desk.pressed = 0;
            if (desk.i3 && wm.mode) {
                int mode = wm.mode, choice = wm.choice;
                wm_input(c);
                if (desk.tde && (mode == TDE_MENU || mode == TDE_PREFS) &&
                    mode == wm.mode && c != ' ' && c != '\r' && c != '\n') {
                    tde_selection(choice);
                    present();
                    continue;
                }
            } else if (!t && desk.tde && (c == '\r' || c == '\n'))
                tde_key('d', 0);
            else if (!t)
                continue;
            else if (t->app == TERMINAL) {
                if (c == '\r' || c == '\n') {
                    if (!tr_strcmp(t->input, "exit")) {
                        if (desk.i3) wm_close();
                        else close_window();
                    } else
                        kwm_command(t, envp);
                    t->length = t->cursor = 0;
                    t->input[0] = 0;
                } else {
                    int scroll = t->scroll, cursor = t->cursor, length = t->length;
                    edit(t, c);
                    if (!scroll && !t->scroll && exposed) {
                        if (c == 8 || c == 127 || (c >= 32 && c <= 126))
                            prompt_edit(t, cursor, length);
                        else prompt(t, 1);
                        present();
                        continue;
                    }
                }
            } else if (t->app == CALC) {
                calc_key(t, c);
                if (exposed && desk.tde) {
                    calc_refresh(t, old_base);
                    present();
                    continue;
                }
            } else if (t->app == FILES)
                browser_key(t, c);
            else if (t->app == KWEB) {
                int editing = t->web->editing && !t->web->error;
                web_key(t, c);
                if (editing && t->web->editing && !t->web->error && exposed) {
                    web_address(t);
                    present();
                    continue;
                }
            } else if (t->app == MONITOR) {
                int step = c == UP ? -1 : c == DOWN ? 1 : c == PAGE_UP ? -process_rows(t) :
                           c == PAGE_DOWN ? process_rows(t) : 0;
                int max = t->sample.total - process_rows(t);
                t->process_top = c == HOME || max <= 0 ? 0 : bound(t->process_top + step, 0, max);
            }
        }
        if (desk.count || desk.i3)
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
