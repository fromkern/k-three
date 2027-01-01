/* SPDX-License-Identifier: EUPL-1.2 */
/* In-memory inputs to the applet's actual URL, status and header parsers. */
#include "wget.c"

static int parse_headers(const char *text, struct framing *f)
{
    struct reader r;
    r.secure = 0;
    r.pos = 0;
    r.end = tr_strlen(text);
    if (r.end >= sizeof(r.data))
        return -1;
    tr_memcpy(r.data, text, r.end);
    return http_headers(&r, f);
}

int check_http(void)
{
    struct url u;
    struct framing f;
    if (!url_parse(&u, "http://example.com") || u.port != 80 ||
        tr_strcmp(u.host, "example.com") || tr_strcmp(u.path, "/"))
        return 1;
    if (!url_parse(&u, "http://127.0.0.1:8080/page?q=ok") || u.port != 8080 ||
        tr_strcmp(u.path, "/page?q=ok"))
        return 2;
    if (!url_parse(&u, "https://example.com") || !u.secure || u.port != 443 ||
        !url_parse(&u, "https://host:8443/a") || u.port != 8443 || tr_strcmp(u.path, "/a"))
        return 10;
    if (url_parse(&u, "ftp://example.com") || url_parse(&u, "http://a:0") ||
        url_parse(&u, "http://host:65536/x") || url_parse(&u, "http://user@host/") ||
        url_parse(&u, "http://host/\r\nX: injected"))
        return 3;
    if (!parse_headers("HTTP/1.1 200 OK\r\nCoNtEnT-LeNgTh: 012 \r\n\r\n", &f) ||
        f.length != 12 || f.chunked)
        return 4;
    if (!parse_headers("HTTP/1.0 200 OK\r\nConnection: close\r\n\r\n", &f) ||
        f.length != -1 || f.chunked)
        return 5;
    if (!parse_headers("HTTP/1.1 200 OK\r\nTransfer-Encoding: Chunked\r\n\r\n", &f) ||
        f.length != -1 || !f.chunked)
        return 6;
    if (parse_headers("HTTP/1.1 200 OK\r\nContent-Length: 1\r\nTransfer-Encoding: chunked\r\n\r\n", &f) ||
        parse_headers("HTTP/1.1 200 OK\r\nContent-Length: 1\r\nContent-Length: 2\r\n\r\n", &f) ||
        parse_headers("HTTP/1.1 200 OK\r\nContent-Length: -1\r\n\r\n", &f))
        return 7;
    if (parse_headers("HTTP/1.1 404 Missing\r\n\r\n", &f) ||
        parse_headers("HTTP/1.1 200 OK\n\n", &f) ||
        parse_headers("HTTP/1.1 200 OK\r\nContent-Encoding: gzip\r\n\r\n", &f))
        return 8;
    if (number("2a;chunk=0", 16) != 42 || number("", 16) != -1 ||
        number("531442", 10) != -1 || number("1000000000000000000", 16) != -1)
        return 9;
    return 0;
}
