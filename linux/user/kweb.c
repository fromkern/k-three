/* SPDX-License-Identifier: EUPL-1.2 */
#include "kwm.h"

static int remote(const char *s)
{
    if (!tr_strncmp(s, "https://", 8)) return 8;
    if (!tr_strncmp(s, "http://", 7)) return 7;
    return 0;
}

int web_file(const char *name)
{
    int n = tr_strlen(name);
    char suffix[6];
    if (n < 4) return 0;
    if (n > 5) name += n - 5;
    for (int i = 0; ; i++) {
        int c = name[i];
        suffix[i] = c >= 'A' && c <= 'Z' ? c + 32 : c;
        if (!c) break;
    }
    return !tr_strcmp(suffix, ".html") || !tr_strcmp(suffix + (n > 4), ".htm");
}

static int join(char *out, const char *base, int len, const char *tail)
{
    if (len >= WEB_URL) return 0;
    tr_memcpy(out, base, len);
    return !tr_strcpy_checked(out + len, WEB_URL - len, tail);
}

/* A typed address starts in the window directory. A hyperlink always
 * resolves against the document, never the process working directory.
 * Remote links cannot switch to a guest file or run a shell command. */
static int resolve(char *out, const char *base, const char *input, int typed)
{
    int prefix = remote(base), dot = 0, n = 0, end = 0, root = prefix;
    if (!input[0]) return 0;
    if (remote(input)) return join(out, "", 0, input);
    if (typed && !tr_strncmp(input, "file:///", 8)) return join(out, "", 0, input + 7);
    while (input[n] && input[n] != '/' && input[n] != '?' && input[n] != '#') {
        if (input[n] == ':') return 0;
        if (input[n] == '.') dot = 1;
        n++;
    }
    if (typed && dot && input[0] != '.' && (input[n] == '/' || !web_file(input)))
        return join(out, "https://", 8, input);
    if (typed) {
        if (input[0] == '/') return join(out, "", 0, input);
        n = tr_strlen(base);
        if (!n || n >= WEB_URL - 1) return 0;
        tr_memcpy(out, base, n);
        if (out[n-1] != '/') out[n++] = '/';
        return !tr_strcpy_checked(out + n, WEB_URL - n, input);
    }
    if (prefix && input[0] == '/' && input[1] == '/')
        return join(out, base, prefix - 2, input);
    while (base[root] && base[root] != '/' && base[root] != '?' && base[root] != '#') root++;
    if (input[0] == '/') return join(out, base, root, input);
    while (base[end] && base[end] != '#' && (input[0] == '#' || base[end] != '?')) end++;
    if (input[0] == '#' || input[0] == '?') return join(out, base, end, input);
    while (end > root && base[end-1] != '/') end--;
    if (end == root) {
        if (root >= WEB_URL - 1) return 0;
        tr_memcpy(out, base, root);
        out[root] = '/';
        return !tr_strcpy_checked(out + root + 1, WEB_URL - root - 1, input);
    }
    return join(out, base, end, input);
}

/* Insert an explicit request path and remove dot segments from remote
 * paths only. Preserve query strings, fragments and the URL authority. */
int web_resolve(char *out, const char *base, const char *input, int typed)
{
    int root, read, write;
    if (!resolve(out, base, input, typed)) return 0;
    root = remote(out);
    if (!root) return 1;
    read = root;
    while (out[read] && out[read] != '/' && out[read] != '?' && out[read] != '#') read++;
    if (read == root) return 0;
    if (out[read] != '/') {
        int len = tr_strlen(out);
        if (len >= WEB_URL - 1) return 0;
        tr_memmove(out + read + 1, out + read, len - read + 1);
        out[read] = '/';
        return 1;
    }
    root = ++read;
    write = root;
    while (out[read] && out[read] != '?' && out[read] != '#') {
        int start = read;
        while (out[read] && out[read] != '/' && out[read] != '?' && out[read] != '#') read++;
        if (out[start] == '.' && (read - start == 1 ||
            (read - start == 2 && out[start+1] == '.'))) {
            if (read - start == 2 && write > root) {
                write--;
                while (write > root && out[write-1] != '/') write--;
            }
            if (out[read] == '/') read++;
        } else {
            if (out[read] == '/') read++;
            while (start < read) out[write++] = out[start++];
        }
    }
    if (read != write) tr_memmove(out + write, out + read, tr_strlen(out + read) + 1);
    return 1;
}

static int local_file(const char *path)
{
    struct tr_stat st;
    long fd, used = 0;
    if (tr_stat_at(TR_AT_FDCWD, path, TR_AT_SYMLINK_NOFOLLOW, &st) ||
        st.mode / 4096 != TR_DT_REG)
        return -1;
    fd = tr_open(path, TR_O_NONBLOCK + TR_O_NOFOLLOW, 0);
    if (fd < 0) return -1;
    if (tr_stat_at(fd, "", TR_AT_EMPTY_PATH, &st) || st.mode / 4096 != TR_DT_REG)
        used = -1;
    while (used >= 0 && used <= WEB_SOURCE) {
        long n = tr_syscall(__NR_read, fd, (long)(web_source + used), WEB_SOURCE + 1 - used);
        if (n == -4) continue;
        if (!n) break;
        if (n < 0) {
            used = -1;
            break;
        }
        used += n;
    }
    tr_close_input(0, fd);
    return used;
}

static int columns(View *t)
{
    return (t->w - 21) / 6;
}

/* Use the document title as a masthead when the body has no opening
 * heading. The hit tester and painter must use the same origin. */
static int body_y(View *t)
{
    struct web_page *p = t->web;
    if (p->title[0] && p->used && p->cells[0] / WEB_RADIX != WEB_HEADING &&
        2 * tr_strlen(p->title) <= columns(t))
        return 61;
    return 35;
}

static int rows(View *t)
{
    return (t->h - body_y(t) - 17) / 10;
}

static void remember(struct web_page *p)
{
    if (!p->address[0]) return;
    if (p->saved == WEB_BACK) {
        for (int i = 1; i < WEB_BACK; i++) {
            tr_strcpy_checked(p->history[i-1], WEB_URL, p->history[i]);
            p->position[i-1] = p->position[i];
        }
        p->saved--;
    }
    tr_strcpy_checked(p->history[p->saved], WEB_URL, p->address);
    p->position[p->saved++] = p->top;
}

static void visit(View *t, const char *url, int reload)
{
    struct web_page *p = t->web;
    char path[WEB_URL];
    int len = 0, top = p->top, net = remote(url);
    p->error = 0;
    p->editing = 0;
    while (url[len] && url[len] != '#') len++;
    if (!len || len >= WEB_URL) {
        p->error = "Invalid address";
        return;
    }
    tr_memcpy(path, url, len);
    path[len] = 0;
    if (reload || tr_strcmp(path, p->address)) {
        int n;
        if (net) {
            p->pending = path;
            redraw();
            n = kwm_download(t, path);
            p->pending = 0;
        } else n = local_file(path);
        if (n < 0) {
            p->error = net ? "Download failed" : "Cannot open file";
            return;
        }
        if (n > WEB_SOURCE) {
            p->error = "Page too large";
            return;
        }
        for (int i = 0; i < n; i++) {
            if (!web_source[i]) {
                p->error = "Binary data";
                return;
            }
        }
        web_source[n] = 0;
        if (!reload) remember(p);
        tr_strcpy_checked(p->address, WEB_URL, path);
        web_parse(p, web_source);
        web_layout(p, columns(t));
    } else if (url[len]) remember(p);
    p->selected = -1;
    p->top = reload ? top : 0;
    p->error = 0;
    if (url[len] && url[len+1]) {
        for (int i = 0; i < p->marks; i++) {
            if (!tr_strcmp(p->mark[i], url + len + 1)) {
                while (p->top + 1 < p->rows && p->lines[p->top+1] <= p->offset[i])
                    p->top++;
                return;
            }
        }
        p->error = "Anchor not found";
    }
}

void web_open(View *t, const char *address)
{
    char url[WEB_URL];
    if (!wm_reserve(t, KWEB)) return;
    t->app = KWEB;
    if (!web_resolve(url, t->path, address, 1)) {
        t->web->error = "Invalid address";
        return;
    }
    visit(t, url, 0);
}

static void follow(View *t, int link)
{
    struct web_page *p = t->web;
    char url[WEB_URL];
    if (link < 0 || link >= p->links) return;
    if (!web_resolve(url, p->address, p->href[link], 0)) {
        p->error = "Unsupported link";
        return;
    }
    visit(t, url, 0);
}

static void back(View *t)
{
    struct web_page *p = t->web;
    if (p->saved) {
        int last = p->saved - 1;
        if (tr_strcmp(p->history[last], p->address))
            visit(t, p->history[last], 1);
        if (!p->error) {
            p->top = p->position[last];
            p->saved--;
            p->selected = -1;
        }
    } else t->app = TERMINAL;
}

static void edit_address(View *t, int key)
{
    struct web_page *p = t->web;
    int n = tr_strlen(p->draft), i = p->cursor;
    if (key == 27) p->editing = 0;
    else if (key == '\n' || key == '\r') {
        if (p->draft[0]) web_open(t, p->draft);
    } else if (key == 21) {
        p->cursor = 0;
        p->draft[0] = 0;
    } else if (key == LEFT || key == RIGHT)
        p->cursor = bound(i + (key == LEFT ? -1 : 1), 0, n);
    else if (key == HOME || key == END) p->cursor = key == HOME ? 0 : n;
    else if ((key == 8 || key == 127) && i) {
        tr_memmove(p->draft + i - 1, p->draft + i, n - i + 1);
        p->cursor--;
    } else if (key == DEL && i < n)
        tr_memmove(p->draft + i, p->draft + i + 1, n - i);
    else if (key >= 32 && key < 127 && n < WEB_URL - 1) {
        tr_memmove(p->draft + i + 1, p->draft + i, n - i + 1);
        p->draft[p->cursor++] = key;
    }
}

void web_key(View *t, int key)
{
    struct web_page *p = t->web;
    p->error = 0;
    if (p->editing) {
        edit_address(t, key);
        return;
    }
    if (key == 'l' || key == 'L' || key == 12 || key == '/') {
        p->editing = 1;
        p->cursor = 0;
        p->draft[0] = 0;
    } else if (key == LEFT || key == 8 || key == 127) back(t);
    else if (key == 'r' && p->address[0]) visit(t, p->address, 1);
    else if (key == 'h') web_open(t, WEB_HOME);
    else if (key == '\t') {
        for (int i = 0; i < p->links; i++) {
            p->selected = (p->selected + 1) % p->links;
            int line = p->link_row[p->selected];
            if (line < 0) continue;
            if (line < p->top || line >= p->top + rows(t)) p->top = line;
            return;
        }
        p->selected = -1;
    } else if (key == '\n' || key == '\r' || key == RIGHT) follow(t, p->selected);
    else {
        p->selected = -1;
        int step = rows(t) - 1;
        if (key == UP) p->top--;
        if (key == DOWN) p->top++;
        if (key == PAGE_UP) p->top -= step;
        if (key == PAGE_DOWN || key == ' ') p->top += step;
        if (key == HOME) p->top = 0;
        if (key == END) p->top = p->rows;
    }
}

#define BACK_BUTTON 1
#define LOCATION 2
#define LINK_BUTTON 3

int web_hit(View *t, int x, int y)
{
    struct web_page *p = t->web;
    if (y >= 16 && y < 31) return x < 21 ? BACK_BUTTON : LOCATION;
    int start = body_y(t);
    if (x >= 9 && y >= start && x < 9 + columns(t)*6 && y < start + rows(t)*10) {
        int line = p->top + (y - start) / 10;
        if (line < p->rows) {
            int offset = p->lines[line] + (x - 9) / 6;
            if (offset < p->lines[line+1] && p->cells[offset] % WEB_RADIX >= ' ') {
                int link = p->cells[offset] / WEB_RADIX - WEB_LINK;
                if (link >= 0) return LINK_BUTTON + link;
            }
        }
    }
    return 0;
}

void web_click(View *t, int hit)
{
    struct web_page *p = t->web;
    p->error = 0;
    p->editing = 0;
    if (hit == BACK_BUTTON) back(t);
    else if (hit == LOCATION) {
        tr_strcpy_checked(p->draft, WEB_URL, p->address);
        p->cursor = tr_strlen(p->draft);
        p->editing = 1;
    } else follow(t, hit - LINK_BUTTON);
}

void web_address(View *t)
{
    struct web_page *p = t->web;
    int x = t->x, y = t->y, cap = (t->w - 31) / 6, start = 0;
    const char *address = p->pending ? p->pending : p->editing ? p->draft : p->address;
    rect(x + 3, y + 17, t->w - 6, 13, SEA);
    glyph(x + 8, y + 20, '<', GOLD);
    if (p->editing && p->cursor >= cap) start = p->cursor - cap + 1;
    text(x + 22, y + 20, address + start, p->editing ? WHITE : MINT, cap);
    if (p->editing) rect(x + 22 + (p->cursor - start)*6, y + 28, 5, 1, GOLD);
}

void web_draw(View *t)
{
    struct web_page *p = t->web;
    int x = t->x, y = t->y, cols = columns(t), count = rows(t), body = body_y(t);
    const char *status = "L address  H home";
    web_layout(p, cols);
    int last = p->rows > count ? p->rows - count : 0;
    p->top = bound(p->top, 0, last);
    web_address(t);
    if (p->pending) {
        text(x + 9, y + 38, "Loading...", GOLD, cols);
        return;
    }
    if (body > 35) {
        large(x + 9, y + 36, p->title, GOLD, 2);
        rect(x + 9, y + 55, t->w - 19, 1, SEA);
    }
    if (!p->used && !p->error) text(x + 9, y + 35, "No visible text", GRAY, cols);
    if (last) {
        int size = count*10*count / p->rows;
        if (size < 3) size = 3;
        rect(x + t->w - 6, y + body, 2, count*10, SEA);
        rect(x + t->w - 6, y + body + (count*10-size)*p->top/last, 2, size, MINT);
    }
    for (int row = 0; row < count && p->top + row < p->rows; row++) {
        int a = p->lines[p->top + row], b = p->lines[p->top + row + 1];
        int ty = y + body + row*10;
        if (b > a && p->cells[a] / WEB_RADIX == WEB_HEADING)
            rect(x + 4, ty, 2, 7, GOLD);
        for (int i = a; i < b && i < a + cols; i++) {
            int cell = p->cells[i], style = cell / WEB_RADIX, c = cell % WEB_RADIX;
            int tx = x + 9 + 6*(i-a);
            int ink = style == WEB_HEADING ? GOLD : style == WEB_CODE ? MINT :
                      style == WEB_EM ? PEACH : WHITE;
            if (c <= ' ') continue;
            if (style >= WEB_LINK) {
                ink = style - WEB_LINK == p->selected ? GOLD : CYAN;
                rect(tx, ty + 8, 5, 1, ink);
            }
            glyph(tx, ty, c, ink);
        }
    }
    if (p->error) status = p->error;
    else if (p->editing) status = "Enter go  Esc cancel";
    else if (p->selected >= 0) status = p->href[p->selected];
    else if (p->clipped || p->lines[p->rows] < p->used) status = "Partial page";
    else if (cols >= 33) status = "L address   H home   F5 reload";
    text(x + 8, y + t->h - 12, status, p->error ? PEACH : p->selected >= 0 ? CYAN : GRAY, cols);
}
