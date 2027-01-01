/* SPDX-License-Identifier: EUPL-1.2 */
/* Static HTML reader. Input is a NUL-terminated, bounded guest buffer.
 * Never evaluate markup or fetch any resources while tokenizing. */
#include "kweb.h"
#include "trklibc.h"

struct reader {
    struct web_page *page;
    int pre, heading, emphasis, code, link, space;
};

static int blank(int c)
{
    return c == ' ' || c == '\n' || c == '\t' || c == '\r' || c == 12;
}

static int lower(int c)
{
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

static int same(const char *s, const char *name)
{
    return !tr_strcmp(s, name);
}

/* Decode printable entities in text and attribute values. Leave unknown
 * names literal, replace unsupported code points with one font fallback. */
static int character(const char **input)
{
    const char *s = *input;
    int c = *s++;
    *input = s;
    if (c == '&') {
        char name[12];
        int n = 0;
        while (s[n] && s[n] != ';' && n < 11) {
            name[n] = s[n];
            n++;
        }
        if (!n || s[n] != ';')
            return '&';
        name[n] = 0;
        if (same(name, "amp")) c = '&';
        else if (same(name, "lt")) c = '<';
        else if (same(name, "gt")) c = '>';
        else if (same(name, "quot")) c = '"';
        else if (same(name, "apos")) c = 39;
        else if (same(name, "nbsp")) c = ' ';
        else if (name[0] == '#') {
            int radix = lower(name[1]) == 'x' ? 16 : 10;
            int i = radix == 16 ? 2 : 1;
            if (i == n)
                return '&';
            c = 0;
            for (; i < n; i++) {
                int d = lower(name[i]);
                if (d >= '0' && d <= '9') d -= '0';
                else if (d >= 'a' && d <= 'f') d -= 'a' - 10;
                else return '&';
                if (d >= radix || c > 1114111)
                    return '&';
                c = radix*c + d;
            }
        } else return '&';
        *input = s + n + 1;
    } else if (c >= 192 && c <= 244) {
        int more = c < 224 ? 1 : c < 240 ? 2 : 3;
        while (more-- && *s >= 128 && *s < 192)
            s++;
        *input = s;
    }
    return c >= 32 && c < 127 ? c : blank(c) ? c : '?';
}

static void put(struct reader *r, int c)
{
    struct web_page *p = r->page;
    int style = r->link ? WEB_LINK + r->link - 1 :
                r->heading ? WEB_HEADING : r->pre || r->code ? WEB_CODE :
                r->emphasis ? WEB_EM : 0;
    if (p->used == WEB_TEXT) {
        p->clipped = 1;
        return;
    }
    p->cells[p->used++] = c + style * WEB_RADIX;
}

static void line(struct reader *r, int force)
{
    struct web_page *p = r->page;
    if (force || (p->used && p->cells[p->used-1] % WEB_RADIX != '\n'))
        put(r, '\n');
    r->space = 0;
}

static void visible(struct reader *r, int c)
{
    struct web_page *p = r->page;
    if (r->pre) {
        if (c == '\r') return;
        if (c == '\t') put(r, ' ');
        put(r, blank(c) && c != '\n' ? ' ' : c);
    } else if (blank(c)) {
        r->space = p->used && p->cells[p->used-1] % WEB_RADIX != '\n';
    } else {
        if (r->space) {
            int link = r->link;
            /* A leading separator belongs to the previous text run. */
            if (p->used && p->cells[p->used-1] / WEB_RADIX < WEB_LINK)
                r->link = 0;
            put(r, ' ');
            r->link = link;
        }
        r->space = 0;
        put(r, c);
    }
}

static const char *skip(const char *s, const char *name)
{
    while (*s) {
        if (*s++ == '<' && *s == '/') {
            int i = 0;
            s++;
            while (name[i] && lower(s[i]) == name[i])
                i++;
            if (!name[i] && (s[i] == '>' || blank(s[i]))) {
                s += i;
                while (*s && *s != '>') s++;
                return *s ? s + 1 : s;
            }
        }
    }
    return s;
}

static const char *tag(struct reader *r, const char *s)
{
    struct web_page *p = r->page;
    char name[16], href[WEB_URL], id[41], alt[81];
    int end = *s == '/', n = 0;
    href[0] = id[0] = alt[0] = 0;
    if (!tr_strncmp(s, "!--", 3)) {
        s += 3;
        while (*s && tr_strncmp(s, "-->", 3)) s++;
        return *s ? s + 3 : s;
    }
    s += end;
    while (*s && !blank(*s) && *s != '>' && *s != '/') {
        if (n < 15) name[n++] = lower(*s);
        s++;
    }
    name[n] = 0;
    while (*s && *s != '>') {
        char attr[12];
        char *dst = 0;
        int limit = 0, quote = 0;
        if (*s == '/' || blank(*s) || *s == '=') {
            s++;
            continue;
        }
        n = 0;
        while (*s && !blank(*s) && *s != '=' && *s != '>') {
            if (n < 11) attr[n++] = lower(*s);
            s++;
        }
        attr[n] = 0;
        while (blank(*s)) s++;
        if (*s != '=') continue;
        s++;
        while (blank(*s)) s++;
        if (*s == '"' || *s == 39) quote = *s++;
        if (same(attr, "href")) {
            dst = href;
            limit = sizeof(href);
        } else if (same(attr, "id")) {
            dst = id;
            limit = sizeof(id);
        } else if (same(attr, "alt")) {
            dst = alt;
            limit = sizeof(alt);
        }
        n = 0;
        while (*s && (quote ? *s != quote : *s != '>' && !blank(*s))) {
            if (dst && n < limit) dst[n++] = character(&s);
            else s++;
        }
        if (dst) dst[n < limit ? n : 0] = 0;
        if (quote && *s) s++;
    }
    if (!*s) return s;
    s++;
    if (!end && (same(name, "script") || same(name, "style") ||
                 same(name, "template") || same(name, "svg")))
        return skip(s, name);
    if (!end && same(name, "title")) {
        n = 0;
        while (*s && *s != '<' && n < 80) {
            int c = character(&s);
            p->title[n++] = blank(c) ? ' ' : c;
        }
        p->title[n] = 0;
        return skip(s, name);
    }
    if (name[0] == 'h' && name[1] >= '1' && name[1] <= '6' && !name[2]) {
        line(r, 0);
        r->heading = !end;
    } else if (same(name, "pre")) {
        line(r, 0);
        r->pre = !end;
        if (!end && *s == '\n') s++;
    } else if (same(name, "br")) line(r, 1);
    else if (same(name, "p") || same(name, "div") || same(name, "li") ||
             same(name, "section") || same(name, "tr") || same(name, "hr") ||
             same(name, "blockquote") || same(name, "header") || same(name, "footer") ||
             same(name, "nav") || same(name, "article") || same(name, "main")) {
        line(r, 0);
        if (!end && same(name, "li")) {
            put(r, '*');
            put(r, ' ');
        }
    } else if (same(name, "td") || same(name, "th")) visible(r, ' ');
    else if (same(name, "code")) r->code = !end;
    else if (same(name, "strong") || same(name, "b") || same(name, "em"))
        r->emphasis = !end;
    else if (same(name, "a")) {
        r->link = 0;
        if (!end && href[0]) {
            if (p->links < WEB_LINKS) {
                tr_strcpy_checked(p->href[p->links], WEB_URL, href);
                r->link = ++p->links;
            } else p->clipped = 1;
        }
    } else if (same(name, "img") && !end) {
        for (int i = 0; alt[i]; i++) visible(r, alt[i]);
    }
    if (!end && id[0] && p->marks < WEB_MARKS) {
        tr_strcpy_checked(p->mark[p->marks], 41, id);
        p->offset[p->marks++] = p->used;
    }
    return s;
}

void web_parse(struct web_page *p, const char *s)
{
    struct reader r;
    tr_memset((char *)&r, 0, sizeof(r));
    r.page = p;
    p->used = p->width = p->links = p->marks = p->top = p->clipped = 0;
    p->selected = -1;
    p->title[0] = 0;
    while (*s && p->used < WEB_TEXT) {
        if (*s == '<' && (s[1] == '/' || s[1] == '!' || s[1] == '?' ||
                          (lower(s[1]) >= 'a' && lower(s[1]) <= 'z')))
            s = tag(&r, s + 1);
        else
            visible(&r, character(&s));
    }
    if (*s) p->clipped = 1;
}

/* Retain positions in the unwrapped document for fragment navigation
 * and reflow. Long unbroken words must also make forward progress. */
void web_layout(struct web_page *p, int width)
{
    int i = 0, anchor = 0;
    if (width <= 0 || width == p->width) return;
    if (p->width && p->top >= 0 && p->top < p->rows)
        anchor = p->lines[p->top];
    p->width = width;
    p->rows = p->top = 0;
    for (int j = 0; j < p->links; j++) p->link_row[j] = -1;
    while (i < p->used && p->rows < WEB_ROWS) {
        int start = i, space = -1;
        p->lines[p->rows] = i;
        if (i <= anchor) p->top = p->rows;
        while (i < p->used && p->cells[i] % WEB_RADIX != '\n' && i - start < width) {
            if (p->cells[i] % WEB_RADIX == ' ') space = i;
            i++;
        }
        if (i < p->used) {
            int c = p->cells[i] % WEB_RADIX;
            if (c == '\n' || c == ' ') i++;
            else if (space > start) i = space + 1;
        }
        for (int j = start; j < i; j++) {
            int link = p->cells[j] / WEB_RADIX - WEB_LINK;
            if (link >= 0 && p->link_row[link] < 0 && p->cells[j] % WEB_RADIX > ' ')
                p->link_row[link] = p->rows;
        }
        p->rows++;
    }
    p->lines[p->rows] = i;
}
