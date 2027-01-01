/* SPDX-License-Identifier: EUPL-1.2 */
#include "kwm.h"

static int page_size(View *t)
{
    return bound((t->h - 50) / 13, 1, FILE_ROWS);
}

/* Directory cookies are opaque. Replay a bounded page from an independent
 * descriptor instead of casting a Linux cookie to a record number. */
static void list(View *t)
{
    struct browser *b = t->files;
    char cells[729];
    int skip = b->first, limit = page_size(t);
    long fd, n, pos;
    b->count = b->more = b->reading = 0;
    b->error = 0;
    fd = tr_open(b->path, TR_O_NONBLOCK, 0);
    if (fd < 0) {
        b->error = "Open failed";
        return;
    }
    for (;;) {
        n = tr_getdents(fd, cells, sizeof(cells));
        if (n == -4)
            continue;
        if (n <= 0) {
            if (n < 0)
                b->error = "Cannot read folder";
            break;
        }
        pos = 0;
        while (pos < n) {
            long size, len;
            char *name = cells + pos + K3_DIRENT_NAME;
            if (n - pos < K3_DIRENT_NAME + 3)
                goto malformed;
            size = cells[pos + K3_DIRENT_RECLEN];
            if (size > n - pos || size < K3_DIRENT_NAME + 3)
                goto malformed;
            len = tr_strnlen(name, size - K3_DIRENT_NAME - 1);
            if (!len || len >= size - K3_DIRENT_NAME - 1 || len >= sizeof(b->names[0]))
                goto malformed;
            for (int j = 0; j < len; j++)
                if (name[j] == '/')
                    goto malformed;
            pos += size;
            if (!tr_strcmp(name, ".") || !tr_strcmp(name, ".."))
                continue;
            if (skip) {
                skip--;
                continue;
            }
            if (b->count == limit) {
                b->more = 1;
                goto finish;
            }
            tr_strcpy_checked(b->names[b->count], sizeof(b->names[0]), name);
            b->types[b->count++] = cells[pos - 1];
        }
    }
    goto finish;
malformed:
    b->error = "Bad directory entry";
finish:
    tr_close_input(0, fd);
    b->selected = b->count ? bound(b->selected, 0, b->count - 1) : 0;
}

void browser_open(View *t)
{
    struct browser *b = t->files;
    if (!b->path[0])
        tr_strcpy_checked(b->path, sizeof(b->path), t->path);
    list(t);
}

static void visit(View *t, const char *name)
{
    struct browser *b = t->files;
    struct tr_stat st;
    if (tr_chdir(b->path) || tr_stat_at(TR_AT_FDCWD, name, TR_AT_SYMLINK_NOFOLLOW, &st)) {
        b->error = "Entry unavailable";
        return;
    }
    /* The file type is the numeric mode from the statx record. Never
     * consume input from /dev/console, a FIFO, or a symbolic link. */
    if (st.mode / 4096 == TR_DT_DIR) {
        char path[256];
        if (tr_chdir(name) || tr_getcwd(path, sizeof(path)) < 0) {
            b->error = "Path unavailable";
            return;
        }
        tr_strcpy_checked(b->path, sizeof(b->path), path);
        b->first = b->selected = 0;
        list(t);
    } else if (st.mode / 4096 == TR_DT_REG) {
        long used = 0, n = 0;
        long fd;
        if (web_file(name)) {
            char path[256];
            int len = tr_strlen(b->path);
            if (len + 1 + tr_strlen(name) >= sizeof(path)) {
                b->error = "Path too long";
                return;
            }
            tr_strcpy_checked(path, sizeof(path), b->path);
            if (len != 1) path[len++] = '/';
            tr_strcpy_checked(path + len, sizeof(path) - len, name);
            web_open(t, path);
            return;
        }
        fd = tr_open(name, TR_O_NOFOLLOW + TR_O_NONBLOCK, 0);
        if (fd < 0) {
            b->error = "File open failed";
            return;
        }
        if (tr_stat_at(fd, "", TR_AT_EMPTY_PATH, &st) || st.mode / 4096 != TR_DT_REG)
            n = -1;
        else while (used < sizeof(b->preview)) {
            n = tr_syscall(__NR_read, fd, (long)(b->preview + used), sizeof(b->preview) - used);
            if (n == -4)
                continue;
            if (n <= 0)
                break;
            used += n;
        }
        tr_close_input(0, fd);
        if (n < 0) {
            b->error = "Read failed";
            return;
        }
        b->truncated = used > PREVIEW;
        if (b->truncated)
            used = PREVIEW;
        for (int i = 0; i < used; i++) {
            int c = b->preview[i];
            if (c != '\n' && (c < 32 || c > 126))
                b->preview[i] = c == '\t' ? ' ' : '.';
        }
        b->preview[used] = 0;
        b->reading = 1;
        b->scroll = 0;
    } else
        b->error = "Special file";
}

void browser_key(View *t, int c)
{
    struct browser *b = t->files;
    int back = c == LEFT || c == 127 || c == 8 || c == 27;
    b->error = 0;
    if (b->reading) {
        if (back)
            list(t);
        else if (c == UP || c == PAGE_UP)
            b->scroll = bound(b->scroll - (c == UP ? 1 : 6), 0, PREVIEW);
        else if (c == DOWN || c == PAGE_DOWN)
            b->scroll += c == DOWN ? 1 : 6;
        return;
    }
    if (back)
        visit(t, "..");
    else if (c == HOME) {
        b->first = b->selected = 0;
        list(t);
    } else if (c == UP && b->selected)
        b->selected--;
    else if (c == DOWN && b->selected + 1 < b->count)
        b->selected++;
    else if ((c == DOWN || c == PAGE_DOWN) && b->more) {
        b->first += b->count;
        b->selected = 0;
        list(t);
    } else if ((c == UP || c == PAGE_UP) && b->first) {
        b->first = bound(b->first - page_size(t), 0, b->first);
        b->selected = page_size(t) - 1;
        list(t);
    } else if ((c == RIGHT || c == '\r' || c == '\n') && b->count)
        visit(t, b->names[b->selected]);
}

static void preview(View *t, int cols)
{
    struct browser *b = t->files;
    int rows = (t->h - 53) / 9;
    int line = 0, pos = 0, col = 0;
    while (b->preview[pos]) {
        if (b->preview[pos] == '\n') {
            line++;
            col = 0;
        } else {
            if (col == cols) {
                line++;
                col = 0;
            }
            col++;
        }
        pos++;
    }
    if (col)
        line++;
    b->scroll = bound(b->scroll, 0, line > rows ? line - rows : 0);
    col = line = 0;
    if (!pos)
        text(t->x + 7, t->y + 35, "(empty file)", GRAY, cols);
    for (int i = 0; i < pos && line < b->scroll + rows; i++) {
        int c = b->preview[i];
        if (c == '\n') {
            line++;
            col = 0;
        } else {
            if (col == cols) {
                line++;
                col = 0;
            }
            if (line >= b->scroll && line < b->scroll + rows && c != ' ')
                glyph(t->x + 7 + col*6, t->y + 35 + (line - b->scroll)*9, c, WHITE);
            col++;
        }
    }
}

void browser_draw(View *t)
{
    struct browser *b = t->files;
    int cols = (t->w - 14) / 6, x = t->x + 7, y = t->y + 19;
    const char *title = b->reading ? b->names[b->selected] : b->path;
    int start = tr_strlen(title) - cols + 3;
    if (!b->reading && b->count > page_size(t))
        list(t);
    text(x, y, "<", GOLD, 1);
    text(x + 15, y, title + (start > 0 ? start : 0), CYAN, cols - 3);
    if (b->reading)
        preview(t, cols);
    else {
        if (!b->count)
            text(x, y + 20, "(empty folder)", GRAY, cols);
        for (int i = 0; i < b->count; i++) {
            int top = y + 13 + i*13, selected = i == b->selected;
            int dir = b->types[i] == TR_DT_DIR;
            if (selected)
                rect(x - 2, top, t->w - 10, 12, SEA);
            if (dir) {
                rect(x, top + 3, 5, 2, GOLD);
                rect(x, top + 5, 10, 5, GOLD);
            } else {
                rect(x + 2, top + 2, 6, 8, MINT);
                rect(x + 3, top + 5, 4, 1, SEA);
            }
            text(x + 15, top + 2, b->names[i], selected ? WHITE : dir ? GOLD : MINT, cols - 4);
            if (selected)
                glyph(t->x + t->w - 12, top + 2, '>', WHITE);
        }
    }
    y = t->y + t->h - 13;
    if (b->error)
        text(x, y, b->error, PEACH, cols);
    else if (b->reading)
        text(x, y, b->truncated ? "Partial  < Back" : "Preview  < Back", GRAY, cols);
    else {
        number(x, y, b->first + (b->count ? b->selected + 1 : 0), GOLD, 5);
        text(x + 32, y, b->more ? "PgDn more" : "Enter open", GRAY, cols - 6);
    }
}
