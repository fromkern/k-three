/* SPDX-License-Identifier: EUPL-1.2 */
#include "kwm.h"
#include "kfetch.h"

/* Retain logical lines in a cell ring. A layout change never inserts
 * permanent line breaks into command output. */
/* Four six-trit lanes fit a positive T27 word. Each lane covers ASCII
 * and the extra 243 used for highlighted fields. Keep all 6561 cells. */
static long place(int position)
{
    int lane = position % 4;
    return lane == 0 ? 1 : lane == 1 ? 729 : lane == 2 ? 531441 : 387420489;
}

int kwm_log_cell(View *t, int position)
{
    return t->log[position/4] / place(position) % 729;
}

static void append(View *t, int c)
{
    long unit = place(t->head);
    long *word = t->log + t->head/4;
    *word += (c - *word / unit % 729) * unit;
    t->head = (t->head + 1) % SCROLL;
    if (t->used < SCROLL)
        t->used++;
}

static void newline(View *t)
{
    append(t, '\n');
}

static void output(View *t, const char *s, int n)
{
    for (int i = 0; i < n; i++) {
        int c = s[i];
        if (c == '\n')
            newline(t);
        else if (c == '\t') {
            append(t, ' ');
            append(t, ' ');
        } else if (c != '\r')
            append(t, c >= 32 && c <= 126 ? c : '?');
    }
}

/* kfetch already abstracts its I/O. Keep Linux reads and redirect only
 * its writes, avoiding a full NOMMU fork and exec for a status query.
 * Each plain report field has an eight-cell label. Store its emphasis
 * above the low five trits of each printable ASCII character. */
static long report_write(void *context, long fd, const char *s, long n)
{
    View *t = context;
    int col = 0;
    if (fd != 1) {
        output(t, s, n);
        return n;
    }
    for (long i = 0; i < n; i++) {
        int c = s[i];
        if (c == '\n') {
            newline(t);
            col = 0;
        } else {
            if (c < 32 || c > 126)
                c = '?';
            append(t, col < 8 ? c + 243 : c);
            col++;
        }
    }
    return n;
}

void kwm_print(View *t, const char *s)
{
    output(t, s, tr_strlen(s));
}

static int at(View *t, int index)
{
    return kwm_log_cell(t, (SCROLL + t->head - t->used + index) % SCROLL);
}

static int term_rows(View *t)
{
    return (t->h - 36) / 9;
}

void prompt(View *t, int active)
{
    int x = t->x + 7, y = t->y + t->h - 14;
    if (desk.i3) y = t->y + 20 + 9*t->painted_rows;
    int width = (t->w - 14) / 6 - 2;
    int start = t->cursor >= width ? t->cursor - width + 1 : 0;
    rect(x, y, t->w - 14, 8, BLACK);
    glyph(x, y, '$', CYAN);
    text(x + 12, y, t->input + start, WHITE, width);
    if (active)
        rect(x + 12 + (t->cursor - start)*6, y + 7, 5, 1, GOLD);
}

/* When neither end of an edit scrolls the line, the prefix before
 * the changed character is already correct in scanout memory. */
void prompt_edit(View *t, int cursor, int length)
{
    int width = (t->w - 14) / 6 - 2;
    if (cursor >= width || t->cursor >= width || cursor != length ||
        t->cursor != t->length || (length != t->length + 1 && length + 1 != t->length)) {
        prompt(t, 1);
        return;
    }
    int x = t->x + 19, y = desk.i3 ? t->y + 20 + 9*t->painted_rows : t->y + t->h - 14;
    int pos = length < t->length ? length : t->length;
    rect(x + pos*6, y, 11, 8, BLACK);
    if (length < t->length && t->input[pos] != ' ')
        glyph(x + pos*6, y, t->input[pos], WHITE);
    rect(x + t->cursor*6, y+7, 5, 1, GOLD);
}

static int output_rows(View *t, int cols)
{
    int rows = 0, n = 0;
    for (int i = 0; i < t->used; i++) {
        if (at(t, i) != '\n')
            n++;
        else {
            rows += n ? (n + cols - 1) / cols : 1;
            n = 0;
        }
    }
    rows += (n + cols - 1) / cols;
    return rows;
}

void terminal_draw(View *t, int active)
{
    int cols = (t->w - 14) / 6, end = t->used, row = 0;
    int x = t->x + 7;
    int skip;
    if (t->welcome && !desk.i3) {
        int cx = t->x + t->w/2;
        int y = t->y + t->h/2 - 33;
        int scale = t->w >= 260 && t->h >= 190 ? 4 : 2;
        int ox = cx - 21*scale;
        large(ox + 2, y + 2, "K-THREE", SEA, scale);
        large(ox, y, "K-THREE", MINT, scale);
        y += 7*scale + 11;
        text(cx - 54, y, "TRINITAS  /  SHELL", WHITE, 18);
        text(cx - 54, y + 15, "Try kfetch or help", GOLD, 18);
        prompt(t, active);
        return;
    }
    int bottom = t->y + t->h - 25;
    if (desk.i3 || t->scroll) {
        int total = output_rows(t, cols);
        t->painted_rows = bound(total, 0, term_rows(t));
        t->scroll = bound(t->scroll, 0, total - t->painted_rows);
        if (desk.i3) bottom = t->y + 20 + (t->painted_rows-1)*9;
    }
    skip = t->scroll;
    while (end && row < term_rows(t)) {
        int last = at(t, end - 1) == '\n' ? end - 1 : end;
        int first = last;
        int begin, ink;
        while (first && at(t, first - 1) != '\n')
            first--;
        ink = first < last && at(t, first) == '$' ? MINT : WHITE;
        begin = last == first ? first : first + (last - first - 1) / cols * cols;
        for (; begin >= first && row < term_rows(t); begin -= cols) {
            if (skip) {
                skip--;
                continue;
            }
            for (int i = 0; i < cols && begin + i < last; i++) {
                int c = at(t, begin + i);
                if (c % 243 != ' ')
                    glyph(x + i*6, bottom - row*9, c % 243, c >= 243 ? GOLD : ink);
            }
            row++;
        }
        end = first;
    }
    if (t->scroll) {
        rect(t->x + t->w - 4, t->y + 19, 2, 9, GOLD);
        text(x, t->y + t->h - 14, "SCROLL   End to return", GOLD, cols);
    } else
        prompt(t, active);
}

static void recall(View *t, int delta)
{
    if (!t->recall)
        tr_strcpy_checked(t->draft, INPUT, t->input);
    t->recall = bound(t->recall + delta, 0, t->saved);
    tr_strcpy_checked(t->input, INPUT, t->recall ?
        t->history[(HISTORY + t->next - t->recall) % HISTORY] : t->draft);
    t->length = tr_strlen(t->input);
    t->cursor = t->length;
}

void edit(View *t, int c)
{
    if (c == PAGE_UP || c == PAGE_DOWN) {
        int page = term_rows(t) - 1;
        t->scroll = bound(t->scroll + (c == PAGE_UP ? page : -page), 0, SCROLL);
        return;
    }
    t->scroll = 0;
    if (c == UP || c == DOWN)
        recall(t, c == UP ? 1 : -1);
    else if (c == LEFT || c == RIGHT)
        t->cursor = bound(t->cursor + (c == LEFT ? -1 : 1), 0, t->length);
    else if (c == HOME || c == END)
        t->cursor = c == HOME ? 0 : t->length;
    else if (c == 27 || c == 21) {
        t->cursor = t->length = t->recall = 0;
        t->input[0] = 0;
    } else if ((c == 8 || c == 127) && t->cursor) {
        t->cursor--;
        tr_memmove(t->input + t->cursor, t->input + t->cursor + 1, t->length - t->cursor);
        t->length--;
    } else if (c == DEL && t->cursor < t->length) {
        tr_memmove(t->input + t->cursor, t->input + t->cursor + 1, t->length - t->cursor);
        t->length--;
    } else if (c >= 32 && c <= 126 && t->length < INPUT - 1) {
        tr_memmove(t->input + t->cursor + 1, t->input + t->cursor, t->length - t->cursor + 1);
        t->input[t->cursor++] = c;
        t->length++;
    }
}

static void child(char **args, char **envp, int *pipe)
{
    tr_close_input(0, pipe[0]);
    tr_close_input(0, desk.fd);
    if (tr_syscall(__NR_dup3, pipe[1], 1, 0) == 1 &&
        tr_syscall(__NR_dup3, pipe[1], 2, 0) == 2) {
        tr_close_input(0, pipe[1]);
        /* Event input belongs to the compositor. A new, writerless pipe
         * supplies EOF to commands that would otherwise consume keys. */
        if (!tr_syscall(__NR_pipe, (long)pipe, 0, 0)) {
            tr_close_input(0, pipe[1]);
            if (!tr_syscall(__NR_dup3, pipe[0], 0, 0)) {
                tr_close_input(0, pipe[0]);
                tr_syscall(__NR_execve, (long)"/bin/kbox", (long)args, (long)envp);
            }
        }
    }
    tr_syscall(__NR_exit, 126, 0, 0);
    __builtin_trap();
}

static int external(View *term, char **args, char **envp, int download)
{
    int pipe[2], status = 0, used = 0;
    long pid, ret;
    char buffer[81];
    if (tr_syscall(__NR_pipe, (long)pipe, 0, 0)) {
        if (!download) kwm_print(term, "pipe failed\n");
        return -1;
    }
    pid = tr_syscall(__NR_fork, 0, 0, 0);
    if (!pid)
        child(args, envp, pipe);
    tr_close_input(0, pipe[1]);
    if (pid < 0) {
        tr_close_input(0, pipe[0]);
        if (!download) kwm_print(term, "fork failed\n");
        return -1;
    }
    for (;;) {
        ret = tr_syscall(__NR_read, pipe[0], (long)buffer, 81);
        if (ret == -4)
            continue;
        if (ret <= 0)
            break;
        if (download) {
            /* Drain even an oversized response so wget can finish and
             * report framing, write and TLS errors before any rendering. */
            if (ret <= WEB_SOURCE - used) {
                tr_memcpy(web_source + used, buffer, ret);
                used += ret;
            } else used = WEB_SOURCE + 1;
        } else output(term, buffer, ret);
    }
    if (ret < 0) {
        if (!download) kwm_print(term, "pipe read failed\n");
        used = -1;
    }
    tr_close_input(0, pipe[0]);
    do {
        ret = tr_syscall(__NR_waitpid, pid, (long)&status, 0);
    } while (ret == -4);
    if (download)
        return ret != pid || status ? -1 : used;
    if (term->used && at(term, term->used - 1) != '\n')
        newline(term);
    if (ret != pid)
        kwm_print(term, "wait failed\n");
    else if (status) {
        char number[27];
        tr_format_long(status % 128 ? status % 128 : status / 256, number, sizeof(number));
        kwm_print(term, status % 128 ? "signal " : "exit ");
        kwm_print(term, number);
        newline(term);
    }
    return 0;
}

int kwm_download(View *t, char *url)
{
    char *args[5];
    args[0] = "wget";
    args[1] = "-O";
    args[2] = "-";
    args[3] = url;
    args[4] = 0;
    return external(t, args, desk.envp, 1);
}

/* The two consoles keep independent paths and scrollback. Only one
 * foreground applet runs at a time. Arguments split on ASCII spaces. */
void kwm_command(struct terminal_window *term, char **envp)
{
    char *args[13];
    int n = 0;
    char *p = term->input;
    term->welcome = term->scroll = term->recall = 0;
    if (*p) {
        tr_strcpy_checked(term->history[term->next], INPUT, p);
        term->next = (term->next + 1) % HISTORY;
        if (term->saved < HISTORY)
            term->saved++;
    }
    kwm_print(term, "$ ");
    kwm_print(term, p);
    newline(term);
    while (*p) {
        while (*p == ' ')
            p++;
        if (!*p)
            break;
        if (n == 12) {
            kwm_print(term, "too many arguments\n");
            return;
        }
        args[n++] = p;
        while (*p && *p != ' ')
            p++;
        if (*p)
            *p++ = 0;
    }
    args[n] = 0;
    if (!n)
        return;
    if (!tr_strcmp(args[0], "clear")) {
        term->head = term->used = 0;
    } else if (!tr_strcmp(args[0], "help")) {
        kwm_print(term, "kfetch uname uptime free pid id ping dns wget\nkweb [path or URL]\nls cd pwd echo cat head tail\ngrep wc mkdir touch rm cp mv\nclear exit   PgUp scroll\nUp/Down history   Alt+Z zoom\n");
    } else if (!tr_strcmp(args[0], "kweb")) {
        if (n > 2) kwm_print(term, "usage: kweb [path or URL]\n");
        else web_open(term, n == 2 ? args[1] : WEB_HOME);
    } else if (!tr_strcmp(args[0], "kfetch")) {
        struct tr_io io;
        if (tr_native_io(&io)) {
            kwm_print(term, "I/O unavailable\n");
            return;
        }
        io.context = term;
        io.write = report_write;
        if (kfetch_run(&io, n, args, "kwm", 1))
            kwm_print(term, "kfetch failed\n");
    } else if (tr_chdir(term->path)) {
        kwm_print(term, "cwd unavailable\n");
    } else if (!tr_strcmp(args[0], "cd")) {
        char next[256];
        if (n > 2 || tr_chdir(n == 2 ? args[1] : "/") || tr_getcwd(next, sizeof(next)) < 0)
            kwm_print(term, "cd failed\n");
        else
            tr_strcpy_checked(term->path, sizeof(term->path), next);
    } else if (!tr_strcmp(args[0], "pwd")) {
        kwm_print(term, term->path);
        newline(term);
    } else {
        external(term, args, envp, 0);
    }
}
