/* SPDX-License-Identifier: EUPL-1.2 */
/* Small HTTP/1.x client for Trinitas. Stream bytes through the guest VFS.
 * Enforce a bounded header and body even for an untrusted peer. */
#include "ping.h"
#include "tls13.h"
#include "ku_system.h"
#include <asm/k3_knet.h>
#include <asm/k3_process.h>

#define MAX_LINE 1458
#define MAX_HEADER 19683
#define MAX_FILE 531441
#define OPEN_EXCLUSIVE 128

struct url {
    char host[254];
    int port, secure;
    const char *path;
};

struct reader {
    long fd;
    int pos, end, secure;
    char data[536];
};

struct framing {
    long length;
    int chunked;
};

static int wget_error(const struct tr_io *io, const char *message)
{
    tr_write_all(io, 2, message, tr_strlen(message));
    return 1;
}

static int url_parse(struct url *url, const char *text)
{
    int i = 0;
    url->secure = !tr_strncmp(text, "https://", 8);
    if (!url->secure && tr_strncmp(text, "http://", 7))
        return 0;
    text += url->secure ? 8 : 7;
    while (*text && *text != '/' && *text != ':') {
        int c = *text++;
        if (i >= 253 || !((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                          (c >= '0' && c <= '9') || c == '-' || c == '.'))
            return 0;
        url->host[i++] = c;
    }
    if (!i)
        return 0;
    url->host[i] = 0;
    url->port = url->secure ? 443 : 80;
    if (*text == ':') {
        text++;
        url->port = 0;
        while (*text >= '0' && *text <= '9') {
            url->port = url->port * 10 + *text++ - '0';
            if (url->port > 65535)
                return 0;
        }
        if (!url->port || (*text && *text != '/'))
            return 0;
    }
    url->path = *text ? text : "/";
    for (i = 0; text[i]; i++)
        if (i >= MAX_LINE || text[i] <= 32 || text[i] > 126 || text[i] == '#')
            return 0;
    return 1;
}

static int http_get(const struct tr_io *io, long fd, const struct url *url)
{
    struct ku_report request;
    request.used = 0;
    ku_add(&request, "GET ");
    ku_add(&request, url->path);
    ku_add(&request, " HTTP/1.1\r\nHost: ");
    ku_add(&request, url->host);
    if (url->port != (url->secure ? 443 : 80)) {
        ku_add(&request, ":");
        ku_number(&request, url->port);
    }
    ku_add(&request, "\r\nUser-Agent: Trinitas-wget/1\r\nAccept: */*\r\n");
    ku_add(&request, "Accept-Encoding: identity\r\nConnection: close\r\n\r\n");
    if (url->secure)
        return request.used > 0 && tls_write(request.text, request.used);
    return request.used > 0 && tr_write_all(io, fd, request.text, request.used) == request.used;
}

/* Keep unread data after the header terminator, even when the body starts
 * in the same TCP segment. A clean EOF and a failed read are distinct. */
static int refill(struct reader *r)
{
    if (r->pos == r->end) {
        r->pos = 0;
        if (r->secure)
            r->end = tls_read(r->data, sizeof(r->data));
        else
            r->end = tr_syscall(__NR_read, r->fd, (long)r->data, sizeof(r->data));
    }
    return r->end - r->pos;
}

static int get_octet(struct reader *r)
{
    if (refill(r) <= 0)
        return -1;
    return r->data[r->pos++];
}

static int http_line(struct reader *r, char *line)
{
    int n = 0;
    while (n < MAX_LINE) {
        int c = get_octet(r);
        if (c == 13) {
            if (get_octet(r) != 10)
                return -1;
            line[n] = 0;
            return n;
        }
        if ((c < 32 && c != 9) || c == 127)
            return -1;
        line[n++] = c;
    }
    return -1;
}

static int matches(const char *text, const char *lower)
{
    while (*text && *lower) {
        int c = *text++;
        if (c >= 'A' && c <= 'Z')
            c += 32;
        if (c != *lower++)
            return 0;
    }
    return !*text && !*lower;
}

static long number(const char *text, int base)
{
    long value = 0;
    int digits = 0;
    while (*text) {
        int c = *text++;
        int digit;
        if (c == ';' && base == 16)
            break;
        if (c >= '0' && c <= '9')
            digit = c - '0';
        else if (base == 16 && c >= 'a' && c <= 'f')
            digit = c - 'a' + 10;
        else if (base == 16 && c >= 'A' && c <= 'F')
            digit = c - 'A' + 10;
        else
            return -1;
        value = value * base + digit;
        if (value > MAX_FILE)
            return -1;
        digits++;
    }
    return digits ? value : -1;
}

static int http_header(struct framing *f, char *line, int n)
{
    int i = 0;
    char *value;
    while (i < n && line[i] != ':') {
        if (line[i] <= 32 || line[i] >= 127)
            return 0;
        i++;
    }
    if (!i || i == n)
        return 0;
    line[i++] = 0;
    while (i < n && (line[i] == ' ' || line[i] == 9))
        i++;
    while (n > i && (line[n-1] == ' ' || line[n-1] == 9))
        line[--n] = 0;
    value = line + i;
    if (matches(line, "content-length")) {
        if (f->length >= 0 || f->chunked)
            return 0;
        f->length = number(value, 10);
        return f->length >= 0;
    }
    if (matches(line, "transfer-encoding")) {
        if (f->length >= 0 || f->chunked || !matches(value, "chunked"))
            return 0;
        f->chunked = 1;
    }
    if (matches(line, "content-encoding") && !matches(value, "identity"))
        return 0;
    return 1;
}

static int http_headers(struct reader *r, struct framing *f)
{
    char line[MAX_LINE];
    int n = http_line(r, line);
    int total = n + 2;
    if (n < 12 || (tr_strncmp(line, "HTTP/1.0 ", 9) && tr_strncmp(line, "HTTP/1.1 ", 9)) ||
        (line[12] && line[12] != ' ') || tr_strncmp(line + 9, "200", 3))
        return 0;
    f->length = -1;
    f->chunked = 0;
    for (;;) {
        n = http_line(r, line);
        total += n + 2;
        if (n < 0 || total > MAX_HEADER)
            return 0;
        if (!n)
            return 1;
        if (!http_header(f, line, n))
            return 0;
    }
}

static long body_bytes(const struct tr_io *io, struct reader *r, long file, long size)
{
    long done = 0;
    while (size < 0 || done < size) {
        int count = refill(r);
        if (!count && size < 0)
            break;
        if (count <= 0)
            return -1;
        if (size >= 0 && count > size - done)
            count = size - done;
        if (count > MAX_FILE - done ||
            tr_write_all(io, file, r->data + r->pos, count) != count)
            return -1;
        r->pos += count;
        done += count;
    }
    return done;
}

static long chunked_body(const struct tr_io *io, struct reader *r, long file)
{
    char line[MAX_LINE];
    long total = 0, meta = 0;
    for (;;) {
        long count;
        int n = http_line(r, line);
        meta += n + 2;
        if (n <= 0 || meta > MAX_HEADER)
            return -1;
        count = number(line, 16);
        if (count < 0 || count > MAX_FILE - total)
            return -1;
        if (!count) {
            do {
                n = http_line(r, line);
                meta += n + 2;
                if (n < 0 || meta > MAX_HEADER)
                    return -1;
            } while (n);
            return total;
        }
        if (body_bytes(io, r, file, count) != count ||
            get_octet(r) != 13 || get_octet(r) != 10)
            return -1;
        total += count;
    }
}

static int http_save(const struct tr_io *io, long fd, const char *name, int secure)
{
    struct reader r;
    struct framing f;
    struct ku_report out;
    int stream = !tr_strcmp(name, "-");
    long file, count;
    r.fd = fd;
    r.secure = secure;
    r.pos = 0;
    r.end = 0;
    if (!http_headers(&r, &f)) {
        if (r.secure && r.end < 0)
            return wget_error(io, "wget: TLS response failed\n");
        if (r.end == -110)
            return wget_error(io, "wget: TCP receive timed out\n");
        if (r.end < 0)
            return wget_error(io, "wget: TCP receive failed\n");
        return wget_error(io, "wget: expected an unambiguous HTTP 200 response\n");
    }
    file = stream ? 1 : tr_open(name, TR_O_WRONLY + TR_O_CREAT + OPEN_EXCLUSIVE + TR_O_NOFOLLOW, 0644);
    if (file < 0)
        return wget_error(io, "wget: cannot create output file (use a new name)\n");
    count = f.chunked ? chunked_body(io, &r, file) : body_bytes(io, &r, file, f.length);
    /* We requested Connection: close. Consume the authenticated EOF
     * even when HTTP framing gave us the length before the peer alert. */
    if (secure && count >= 0 && (r.pos != r.end || tls_read(r.data, 1) != 0))
        count = -1;
    if (!stream && tr_syscall(__NR_close, file, 0, 0))
        count = -1;
    if (count < 0) {
        if (!stream && tr_unlink(name))
            return wget_error(io, "wget: incomplete download, could not remove partial file\n");
        return wget_error(io, "wget: incomplete response or write failure\n");
    }
    if (stream)
        return 0;
    out.used = 0;
    if (secure)
        ku_add(&out, "TLS 1.3 verified\n");
    ku_add(&out, "HTTP 200 OK\nSaved ");
    ku_add(&out, name);
    ku_add(&out, " (");
    ku_number(&out, count);
    ku_add(&out, " bytes)\n");
    return ku_flush(io, &out);
}

int knet_wget(const struct tr_io *io, int argc, char **argv)
{
    struct url url;
    struct knet_peer peer;
    long fd, result;
    int status = 0;
    const char *name = "index.html";
    if (argc == 4 && !tr_strcmp(argv[1], "-O"))
        name = argv[2];
    else if (argc != 2)
        name = "";
    if (!*name || !url_parse(&url, argv[argc-1])) {
        wget_error(io, "usage: wget [-O FILE|-] http[s]://HOST[:PORT][/PATH]\n");
        return 2;
    }
    fd = tr_open(KNET_DEVICE, 2, 0);
    if (fd < 0)
        return wget_error(io, "wget: cannot open /dev/knet\n");
    peer.port = url.port;
    peer.address = knet_parse_address(url.host);
    if (url.secure && peer.address >= 0)
        status = wget_error(io, "wget: HTTPS requires a DNS name\n");
    if (peer.address < 0)
        status = knet_lookup(io, fd, url.host, 16843009, &peer.address);
    if (!status) {
        result = tr_syscall(__NR_ioctl, fd, KNET_CONNECT, (long)&peer);
        if (result == -101)
            status = wget_error(io, "wget: network unreachable\n");
        else if (result == -111)
            status = wget_error(io, "wget: connection refused\n");
        else if (result == -110)
            status = wget_error(io, "wget: connection timed out\n");
        else if (result)
            status = wget_error(io, "wget: TCP connect failed\n");
        else {
            int stage = url.secure ? tls_start(io, fd, url.host) : 0;
            if (stage == 1)
                status = wget_error(io, "wget: K3Crypto unavailable\n");
            else if (stage == 6)
                status = wget_error(io, "wget: TLS certificate verification failed\n");
            else if (stage) {
                struct ku_report err;
                err.used = 0;
                ku_add(&err, "wget: TLS handshake failed at stage ");
                ku_number(&err, stage);
                ku_add(&err, "\n");
                if (err.used > 0)
                    tr_write_all(io, 2, err.text, err.used);
                status = 1;
            } else {
                if (!http_get(io, fd, &url))
                    status = wget_error(io, "wget: request failed\n");
                else
                    status = http_save(io, fd, name, url.secure);
                if (url.secure)
                    tls_stop();
            }
        }
    }
    if (tr_syscall(__NR_close, fd, 0, 0))
        return wget_error(io, "wget: close failed\n");
    return status;
}
