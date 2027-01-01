/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef KWEB_H
#define KWEB_H

#define WEB_HOME "/web/index.html"
#define WEB_URL 256
#define WEB_SOURCE 19683
#define WEB_TEXT 6561
#define WEB_ROWS 729
#define WEB_LINKS 12
#define WEB_MARKS 18
#define WEB_BACK 3

/* The low five trits hold printable ASCII or a hard line break. */
#define WEB_RADIX 243
#define WEB_HEADING 1
#define WEB_EM 2
#define WEB_CODE 3
#define WEB_LINK 4

struct web_page {
    int *cells;
    int used, width, rows, lines[WEB_ROWS + 1], clipped;
    char title[81], href[WEB_LINKS][WEB_URL], mark[WEB_MARKS][41];
    int links, marks, offset[WEB_MARKS], link_row[WEB_LINKS];
    char address[WEB_URL], draft[WEB_URL], history[WEB_BACK][WEB_URL];
    int saved, position[WEB_BACK], top, selected, editing, cursor;
    const char *error, *pending;
};

void web_parse(struct web_page *page, const char *source);
void web_layout(struct web_page *page, int width);
int web_resolve(char *out, const char *base, const char *input, int typed);
#endif
