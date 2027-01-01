/* SPDX-License-Identifier: EUPL-1.2 */
#include "kwm.h"

static void report(const char *s)
{
    tr_syscall(__NR_write, 2, (long)s, tr_strlen(s));
}

/* Exercise both stream positions and reject a partially invalid batch.
 * Preserve the original pixels, even if a check after the write fails. */
static int probe(int fd)
{
    char saved[27], ramp[27], actual[27];
    int i, reader, writer, result = 1;
    struct k3fb_batch *b = &desk.batch;
    struct k3fb_stamps *s = &desk.stamps;

    if (tr_syscall(__NR_read, fd, (long)saved, 27) != 27)
        return 1;
    reader = tr_open("/dev/fb0", 0, 0);
    if (reader < 0)
        return 2;
    writer = tr_open("/dev/fb0", 1, 0);
    if (writer < 0) {
        tr_close_input(0, reader);
        return 3;
    }
    for (i = 0; i < 27; i++)
        ramp[i] = i;
    b->count = 2;
    b->rects[0].width = 27;
    b->rects[0].height = 1;
    b->rects[0].color = 12;
    b->rects[1].x = desk.width - 1;
    b->rects[1].width = 2;
    b->rects[1].height = 1;
    s->count = 2;
    s->items[0].color = 20;
    s->items[0].first = 4782969 + 2;
    s->items[0].last = 2187;
    s->items[1].x = desk.width - 4;
    if (tr_syscall(__NR_write, writer, (long)ramp, 27) == 27 &&
        tr_syscall(__NR_ioctl, reader, K3FB_RECTS, (long)b) == -9 &&
        tr_syscall(__NR_ioctl, fd, K3FB_RECTS, (long)b) == -22 &&
        tr_syscall(__NR_ioctl, reader, K3FB_STAMPS, (long)s) == -9 &&
        tr_syscall(__NR_ioctl, fd, K3FB_STAMPS, (long)s) == -22 &&
        tr_syscall(__NR_read, reader, (long)actual, 27) == 27 &&
        !tr_memcmp(ramp, actual, 27)) {
        ramp[0] = 27;
        if (tr_syscall(__NR_write, writer, (long)ramp, 1) == -22)
            result = 0;
    }
    tr_close_input(0, reader);
    tr_close_input(0, writer);
    if (!result) {
        /* Only top-row trits are set, so the initial 27-cell save covers
         * every pixel changed by this test. */
        s->items[1].x = 1;
        s->items[1].first = 10460353203L;
        if (tr_syscall(__NR_ioctl, fd, K3FB_STAMPS, (long)s) != -22)
            result = 6;
        s->count = 1;
        reader = tr_open("/dev/fb0", 0, 0);
        ramp[0] = ramp[2] = ramp[4] = 20;
        if (reader < 0 || tr_syscall(__NR_ioctl, fd, K3FB_STAMPS, (long)s) ||
            tr_syscall(__NR_read, reader, (long)actual, 27) != 27 ||
            tr_memcmp(ramp, actual, 27))
            result = 7;
        if (reader >= 0)
            tr_close_input(0, reader);
    }
    writer = tr_open("/dev/fb0", 1, 0);
    if (writer < 0)
        return 4;
    if (tr_syscall(__NR_write, writer, (long)saved, 27) != 27)
        result = 5;
    tr_close_input(0, writer);
    return result;
}

void tr_linux_start(int argc, char **argv, char **envp)
{
    struct k3fb_info info;
    int rc = 1;
    int web = argc && !tr_strcmp(argv[0], "kweb");
    int direct = argc && !tr_strcmp(argv[0], "i3");
    int desktop = argc && !tr_strcmp(argv[0], "tde");
    desk.tde = desktop || (!web && argc == 2 && !tr_strcmp(argv[1], "--tde"));
    desk.i3 = desk.tde || direct || (!web && argc == 2 && !tr_strcmp(argv[1], "--i3"));
    desk.fd = tr_open("/dev/fb0", 2, 0);
    if (desk.fd < 0)
        report("kwm: open /dev/fb0 failed\n");
    else if (tr_syscall(__NR_ioctl, desk.fd, K3FB_INFO, (long)&info) ||
             !((info.width == 324 && info.height == 216) ||
               (info.width == 486 && info.height == 324)) || info.colors != 27)
        report("kwm: incompatible framebuffer\n");
    else {
        desk.width = info.width;
        desk.height = info.height;
    }
    if (!desk.width)
        rc = 1;
    else if (desktop && argc > 1)
        report("usage: tde\n");
    else if (direct && argc > 1)
        report("usage: i3\n");
    else if (!web && argc == 2 && !tr_strcmp(argv[1], "--check")) {
        rc = probe(desk.fd);
        if (rc)
            report("kwm: framebuffer check failed\n");
        else {
            report(desk.width == 324 ? "fb0: 324x216" : "fb0: 486x324");
            report(", 27 colors, pixel readback and bounds verified\n");
        }
    } else if (web && argc > 2) {
        report("usage: kweb [path or URL]\n");
    } else if (!web && !desk.i3 && argc > 1) {
        report("usage: kwm [--check|--i3|--tde]\n");
    } else if (info.attached != 1) {
        report("kwm: no display attached, start with make boot-kwm\n");
    } else {
        rc = kwm_run(envp, web ? (argc == 2 ? argv[1] : WEB_HOME) : 0);
        if (rc)
            report("kwm: display or console I/O failed\n");
    }
    if (desk.fd >= 0)
        tr_close_input(0, desk.fd);
    tr_syscall(__NR_exit, rc, 0, 0);
    __builtin_trap();
}
