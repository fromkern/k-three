/* SPDX-License-Identifier: EUPL-1.2 */
/* RFC 8446, authenticated client profile. All protocol state, TLS records,
 * labels, transcript and sequencing live in this T27 process. K3Crypto
 * accepts individual primitive requests, never a socket or a URL. */
#include "tls13.h"
#include "trlinux.h"
#include <asm/k3_process.h>
#include <asm/k3_knet.h>

static int primitive(int op, const char *src, int n, char *out, int capacity)
{
    struct knet_crypto c;
    c.op = op;
    c.input = (char *)src;
    c.count = n;
    c.output = out;
    c.capacity = capacity;
    return tr_syscall(__NR_ioctl, tls.fd, KNET_CRYPTO, (long)&c);
}

static int u16(const char *p)
{
    return p[0] * 256 + p[1];
}

static void put16(char *p, int n)
{
    p[0] = n / 256;
    p[1] = n % 256;
}

static int hash_to(int end, char *out)
{
    return primitive(K3C_HASH, tls_transcript, end, out, 32) == 32;
}

static int mac32(const char *key, const char *value, char *result)
{
    tr_memcpy(tls_work, key, 32);
    tr_memcpy(tls_work + 32, value, 32);
    return primitive(K3C_HMAC, tls_work, 64, result, 32) == 32;
}

/* All outputs in this suite fit a single HKDF-Expand block. */
static int expand(const char *key, const char *label, const char *context,
                  char *out, int n)
{
    char result[32];
    int len = tr_strlen(label);
    int p = 41 + len;
    if (n <= 0 || n > 32 || len > 249)
        return 0;
    tr_memcpy(tls_work, key, 32);
    put16(tls_work + 32, n);
    tls_work[34] = 6 + len;
    tr_memcpy(tls_work + 35, "tls13 ", 6);
    tr_memcpy(tls_work + 41, label, len);
    tls_work[p++] = context ? 32 : 0;
    if (context) {
        tr_memcpy(tls_work + p, context, 32);
        p += 32;
    }
    tls_work[p++] = 1;
    if (primitive(K3C_HMAC, tls_work, p, result, 32) != 32)
        return 0;
    tr_memcpy(out, result, n);
    tr_memset(result, 0, 32);
    return 1;
}

static int traffic_keys(struct tls_keys *keys, const char *secret)
{
    keys->sequence = 0;
    return expand(secret, "key", 0, keys->key, 16) &&
           expand(secret, "iv", 0, keys->iv, 12);
}

static int exact(char *dst, int size)
{
    int done = 0;
    while (done < size) {
        long n = tr_syscall(__NR_read, tls.fd, (long)(dst + done), size - done);
        if (n <= 0 || n > size - done)
            return 0;
        done += n;
    }
    return 1;
}

/* XOR belongs to the TLS wire nonce. Native bitwise operators act on
 * trits, so combine only the individual octets at this boundary. */
static int xor_octet(int a, int b)
{
    int i, out = 0;
    for (i = 1; i < 256; i *= 2)
        out += ((a / i + b / i) % 2) * i;
    return out;
}

static int protect(struct tls_keys *k, int op, int n)
{
    int i, expected = op == K3C_SEAL ? n + 16 : n - 16;
    long seq = k->sequence;
    if (seq >= 8388608 || expected < 1 || expected > TLS_LIMIT)
        return 0;
    tr_memcpy(tls_work, k->key, 16);
    tr_memcpy(tls_work + 16, k->iv, 12);
    for (i = 27; i >= 20; i--) {
        tls_work[i] = xor_octet(tls_work[i], seq % 256);
        seq /= 256;
    }
    put16(tls_work + 28, 5);
    tr_memcpy(tls_work + 30, tls_record, n + 5);
    if (primitive(op, tls_work, 35 + n, tls_record + 5, expected) != expected)
        return 0;
    k->sequence++;
    return 1;
}

static int send_record(int type, const char *data, int n, int encrypted)
{
    int len = encrypted ? n + 17 : n;
    if (n < 0 || n > 16384)
        return 0;
    tls_record[0] = encrypted ? 23 : type;
    put16(tls_record + 1, encrypted ? 771 : 769);
    put16(tls_record + 3, len);
    tr_memcpy(tls_record + 5, data, n);
    if (encrypted) {
        tls_record[5 + n] = type;
        if (!protect(&tls.tx, K3C_SEAL, n + 1))
            return 0;
    }
    return tr_write_all(tls.io, tls.fd, tls_record, len + 5) == len + 5;
}

/* Return the authenticated inner type. TCP EOF never means close_notify. */
static int receive_record(int encrypted, int allow_ccs)
{
    int n, type;
    for (;;) {
        if (!exact(tls_record, 5) || u16(tls_record + 1) != 771)
            return -1;
        n = u16(tls_record + 3);
        type = tls_record[0];
        if (!n || n > TLS_LIMIT || !exact(tls_record + 5, n))
            return -1;
        if (type != 20)
            break;
        if (!allow_ccs || n != 1 || tls_record[5] != 1 || ++tls.ccs > 4)
            return -1;
    }
    if (encrypted) {
        if (type != 23 || n < 17 || !protect(&tls.rx, K3C_OPEN, n))
            return -1;
        n -= 16;
        while (n && !tls_record[4 + n])
            n--;
        if (!n)
            return -1;
        type = tls_record[4 + n];
        n--;
    }
    if (n > 16384)
        return -1;
    tls.pos = 5;
    tls.end = n + 5;
    return type;
}

static int client_hello(const char *host, const char *private_key)
{
    char *h = tls_transcript;
    int n = tr_strlen(host);
    int pos = 4, ext;
    if (!n || n > 253)
        return 0;
    put16(h + pos, 771);
    pos += 2;
    if (primitive(K3C_RANDOM, 0, 0, h + pos, 32) != 32)
        return 0;
    pos += 32;
    h[pos++] = 0;
    put16(h + pos, 2);
    put16(h + pos + 2, 4865);
    pos += 4;
    h[pos++] = 1;
    h[pos++] = 0;
    ext = pos;
    pos += 2;
    /* server_name */
    put16(h + pos, 0);
    put16(h + pos + 2, n + 5);
    put16(h + pos + 4, n + 3);
    h[pos + 6] = 0;
    put16(h + pos + 7, n);
    tr_memcpy(h + pos + 9, host, n);
    pos += 9 + n;
    /* supported_versions, supported_groups, signature_algorithms */
    put16(h + pos, 43);
    put16(h + pos + 2, 3);
    h[pos + 4] = 2;
    put16(h + pos + 5, 772);
    pos += 7;
    put16(h + pos, 10);
    put16(h + pos + 2, 4);
    put16(h + pos + 4, 2);
    put16(h + pos + 6, 29);
    pos += 8;
    put16(h + pos, 13);
    put16(h + pos + 2, 6);
    put16(h + pos + 4, 4);
    put16(h + pos + 6, 1027);
    put16(h + pos + 8, 2052);
    pos += 10;
    /* Certificate chains can use other SHA-2 signatures. */
    put16(h + pos, 50);
    put16(h + pos + 2, 20);
    put16(h + pos + 4, 18);
    pos += 6;
    for (int i = 4; i <= 6; i++) {
        put16(h + pos, 256 * i + 1);
        put16(h + pos + 2, 256 * i + 3);
        put16(h + pos + 4, 2048 + i);
        pos += 6;
    }
    put16(h + pos, 51);
    put16(h + pos + 2, 38);
    put16(h + pos + 4, 36);
    put16(h + pos + 6, 29);
    put16(h + pos + 8, 32);
    if (primitive(K3C_PUBLIC, private_key, 32, h + pos + 10, 32) != 32)
        return 0;
    pos += 42;
    put16(h + ext, pos - ext - 2);
    h[0] = 1;
    h[1] = 0;
    put16(h + 2, pos - 4);
    tls.used = pos;
    tls.processed = pos;
    return send_record(22, h, pos, 0);
}

/* Preserve message boundaries even across split or coalesced records. */
static int next_message(int expected, int encrypted)
{
    char *p = tls_transcript + tls.processed;
    int n;
    for (;;) {
        int have = tls.used - tls.processed;
        if (have >= 4) {
            if (p[0] != expected || p[1])
                return -1;
            n = u16(p + 2);
            if (n > TLS_TRANSCRIPT - tls.processed - 4)
                return -1;
            if (have >= n + 4) {
                tls.processed += 4 + n;
                return n;
            }
        }
        if (receive_record(encrypted, 1) != 22)
            return -1;
        n = tls.end - tls.pos;
        if (!n || n > TLS_TRANSCRIPT - tls.used)
            return -1;
        tr_memcpy(tls_transcript + tls.used, tls_record + 5, n);
        tls.used += n;
    }
}

static int server_hello(char *key)
{
    char *msg = tls_transcript + tls.processed + 4;
    int n = next_message(2, 0), pos = 40, version = 0, share = 0;
    if (n < 40 || tls.used != tls.processed || u16(msg) != 771 ||
        msg[34] || u16(msg + 35) != 4865 || msg[37] || u16(msg + 38) != n - 40)
        return 0;
    while (pos < n) {
        int kind, len;
        if (pos + 4 > n)
            return 0;
        kind = u16(msg + pos);
        len = u16(msg + pos + 2);
        pos += 4;
        if (len > n - pos)
            return 0;
        if (kind == 43 && !version && len == 2 && u16(msg + pos) == 772)
            version = 1;
        else if (kind == 51 && !share && len == 36 &&
                 u16(msg + pos) == 29 && u16(msg + pos + 2) == 32) {
            tr_memcpy(key + 32, msg + pos + 4, 32);
            share = 1;
        } else
            return 0;
        pos += len;
    }
    return version && share;
}

static int extensions(void)
{
    int pos = 2, name = 0, groups = 0;
    char *m = tls_transcript + tls.processed + 4;
    int n = next_message(8, 1);
    if (n < 2 || u16(m) != n - 2)
        return 0;
    while (pos < n) {
        int kind, len;
        if (n - pos < 4)
            return 0;
        kind = u16(m + pos);
        len = u16(m + pos + 2);
        pos += 4;
        if (len > n - pos)
            return 0;
        if (!kind && !len && !name)
            name = 1;
        else if (kind == 10 && !groups && len >= 4 && !(len % 2) && u16(m + pos) == len - 2)
            groups = 1;
        else
            return 0;
        pos += len;
    }
    return 1;
}

static int certificate(const char *host)
{
    char *m = tls_transcript + tls.processed + 4;
    int n = next_message(11, 1), pos = 4;
    int len = tr_strlen(host), out = len + 2;
    if (n <= 4 || m[0] || m[1] || u16(m + 2) != n - 4)
        return 0;
    put16(tls_work, len);
    tr_memcpy(tls_work + 2, host, len);
    while (pos < n) {
        if (n - pos < 5 || m[pos])
            return 0;
        len = u16(m + pos + 1);
        pos += 3;
        if (!len || len > n - pos - 2 || len + 2 > K3C_MAX - out)
            return 0;
        put16(tls_work + out, len);
        tr_memcpy(tls_work + out + 2, m + pos, len);
        pos += len;
        out += len + 2;
        /* No per-certificate extensions were solicited. */
        if (u16(m + pos))
            return 0;
        pos += 2;
    }
    tls.pub_len = primitive(K3C_CERT, tls_work, out, tls.pub, sizeof(tls.pub));
    return tls.pub_len > 0;
}

static int certificate_verify(void)
{
    int before = tls.processed;
    char *m = tls_transcript + before + 4;
    int n = next_message(15, 1), pos, scheme;
    const char *context = "TLS 1.3, server CertificateVerify";
    int len = tr_strlen(context);
    if (n <= 4 || n > 1028 || u16(m + 2) != n - 4)
        return 0;
    scheme = u16(m);
    if (scheme != 1027 && scheme != 2052)
        return 0;
    tls_work[0] = scheme == 1027 ? 1 : 2;
    put16(tls_work + 1, tls.pub_len);
    tr_memcpy(tls_work + 3, tls.pub, tls.pub_len);
    pos = 3 + tls.pub_len;
    tr_memcpy(tls_work + pos, m + 2, n - 2);
    pos += n - 2;
    tr_memset(tls_work + pos, 32, 64);
    pos += 64;
    tr_memcpy(tls_work + pos, context, len + 1);
    pos += len + 1;
    if (!hash_to(before, tls_work + pos))
        return 0;
    return primitive(K3C_SIGNATURE, tls_work, pos + 32, 0, 0) == 0;
}

struct secrets {
    char pair[64], shared[32], empty[32], zero[32];
    char digest[32], derived[32], hs[32], master[32];
    char client[32], server[32], key[32], finished[36];
};

static int start_keys(struct secrets *s)
{
    return primitive(K3C_EXCHANGE, s->pair, 64, s->shared, 32) == 32 &&
           hash_to(0, s->empty) && hash_to(tls.processed, s->digest) &&
           mac32(s->zero, s->zero, s->key) &&
           expand(s->key, "derived", s->empty, s->derived, 32) &&
           mac32(s->derived, s->shared, s->hs) &&
           expand(s->hs, "c hs traffic", s->digest, s->client, 32) &&
           expand(s->hs, "s hs traffic", s->digest, s->server, 32) &&
           traffic_keys(&tls.tx, s->client) && traffic_keys(&tls.rx, s->server) &&
           expand(s->hs, "derived", s->empty, s->derived, 32) &&
           mac32(s->derived, s->zero, s->master);
}

static int finish_exchange(struct secrets *s)
{
    int i, mismatch = 0, before = tls.processed;
    if (next_message(20, 1) != 32 || tls.used != tls.processed ||
        !hash_to(before, s->digest) ||
        !expand(s->server, "finished", 0, s->key, 32) ||
        !mac32(s->key, s->digest, s->finished))
        return 0;
    for (i = 0; i < 32; i++) {
        int d = tls_transcript[before + 4 + i] - s->finished[i];
        mismatch += d * d;
    }
    if (mismatch || !hash_to(tls.processed, s->digest))
        return 0;
    s->finished[0] = 20;
    s->finished[1] = 0;
    put16(s->finished + 2, 32);
    return expand(s->client, "finished", 0, s->key, 32) &&
           mac32(s->key, s->digest, s->finished + 4) &&
           send_record(22, s->finished, 36, 1) &&
           expand(s->master, "c ap traffic", s->digest, s->client, 32) &&
           expand(s->master, "s ap traffic", s->digest, s->server, 32) &&
           traffic_keys(&tls.tx, s->client) && traffic_keys(&tls.rx, s->server);
}

static void clear_session(void)
{
    tr_memset(tls_record, 0, TLS_LIMIT + 5);
    tr_memset(tls_transcript, 0, TLS_TRANSCRIPT);
    tr_memset(tls_work, 0, K3C_MAX);
    tr_memset((char *)&tls, 0, sizeof(tls));
}

int tls_start(const struct tr_io *io, long fd, const char *host)
{
    struct secrets s;
    int status = 0;
    /* tls is zero-filled at exec and cleared on every exit. */
    tls.fd = fd;
    tls.io = io;
    tr_memset(s.zero, 0, 32);
    if (primitive(K3C_RANDOM, 0, 0, s.pair, 32) != 32)
        status = 1;
    else if (!client_hello(host, s.pair))
        status = 2;
    else if (!server_hello(s.pair))
        status = 3;
    else if (!start_keys(&s))
        status = 4;
    else if (!extensions())
        status = 5;
    else if (!certificate(host))
        status = 6;
    else if (!certificate_verify())
        status = 7;
    else if (!finish_exchange(&s))
        status = 8;
    tr_memset((char *)&s, 0, sizeof(s));
    tls.pos = tls.end = 0;
    tls.processed = tls.used = 0;
    if (status)
        clear_session();
    return status;
}

int tls_write(const char *data, int n)
{
    return send_record(23, data, n, 1);
}

/* Session tickets may be fragmented and coalesced. Never resume or
 * accept early data. Reject key updates and other unsupported messages. */
static int tickets(void)
{
    int n = tls.end - tls.pos;
    if (!n || n > TLS_TRANSCRIPT - tls.used)
        return 0;
    tr_memcpy(tls_transcript + tls.used, tls_record + tls.pos, n);
    tls.used += n;
    tls.pos = tls.end;
    while (tls.used - tls.processed >= 4) {
        char *p = tls_transcript + tls.processed;
        if (p[0] != 4 || p[1])
            return 0;
        n = u16(p + 2);
        if (n < 13 || n > TLS_TRANSCRIPT - 4)
            return 0;
        if (tls.used - tls.processed < n + 4)
            break;
        tls.processed += n + 4;
    }
    if (tls.processed == tls.used)
        tls.processed = tls.used = 0;
    return 1;
}

int tls_read(char *data, int n)
{
    int records = 0;
    if (tls.closed)
        return 0;
    while (tls.pos == tls.end) {
        int type = receive_record(1, 0);
        if (++records > 32)
            return -1;
        if (type == 22) {
            if (!tickets())
                return -1;
            continue;
        }
        if (tls.used)
            return -1;
        if (type == 21 && tls.end == 7 && tls_record[5] == 1 && !tls_record[6]) {
            tls.closed = 1;
            return 0;
        }
        if (type != 23)
            return -1;
    }
    if (n > tls.end - tls.pos)
        n = tls.end - tls.pos;
    tr_memcpy(data, tls_record + tls.pos, n);
    tls.pos += n;
    return n;
}

void tls_stop(void)
{
    char close_alert[2];
    close_alert[0] = 1;
    close_alert[1] = 0;
    send_record(21, close_alert, 2, 1);
    clear_session();
}
