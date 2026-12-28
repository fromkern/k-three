/* SPDX-License-Identifier: EUPL-1.2 */
#include "kcontrol.h"
#include "trlinux.h"

#define is(a,b) (tr_strcmp((a),(b)) == 0)
int kc_command(const char *word)
{
    return is(word, "kctl") || is(word, "systemctl") || is(word, "journalctl") ||
           is(word, "systemd-analyze") || is(word, "systemd-cat") || is(word, "systemd-run") ||
           is(word, "shutdown") || is(word, "poweroff") || is(word, "halt") || is(word, "reboot") ||
           is(word, "hostnamectl") || is(word, "timedatectl");
}

static int fail(const struct tr_io *io, const char *s)
{
    tr_write_all(io, 2, s, tr_strlen(s));
    return 2;
}

static int receive(char *out, long n)
{
    while (n > 0) {
        long got = tr_syscall(__NR_read, KC_RECV, (long)out, n);
        if (got == -4) continue;
        if (got <= 0) return -1;
        n -= got;
        out += got;
    }
    return 0;
}

static int exchange(int argc, char **argv, char **envp, const struct tr_io *io)
{
    struct kc_request req;
    int i, head[2], error = 0;
    char text[243];
    if (argc < 1 || argc > KC_ARGS) return fail(io, "kctl: argument count out of range\n");
    tr_memset((char *)&req, 0, sizeof(req));
    req.argc = argc;
    for (i = 0; i < argc; i++)
        if (tr_strcpy_checked(req.argv[i], KC_TEXT, argv[i]))
            return fail(io, "kctl: argument too long\n");
    if (argc == 3 && is(argv[1], "import-environment")) {
        long n = tr_strlen(argv[2]);
        for (i = 0; envp[i]; i++)
            if (!tr_strncmp(envp[i], argv[2], n) && envp[i][n] == '=') break;
        if (!envp[i] || tr_strcpy_checked(req.argv[2], KC_TEXT, envp[i]))
            return fail(io, "kctl: variable missing or oversized\n");
    }
    if (tr_syscall(__NR_write, KC_SEND, (long)&req, sizeof(req)) != sizeof(req) ||
        receive((char *)head, 2) || head[1] < 0 || head[1] > KC_REPLY)
        return fail(io, "kctl: control channel unavailable\n");
    while (head[1]) {
        int n = head[1] < (int)sizeof(text) ? head[1] : (int)sizeof(text);
        if (receive(text, n)) return fail(io, "kctl: incomplete reply\n");
        if (tr_write_all(io, head[0] == 2 ? 2 : 1, text, n) != n) error = 1;
        head[1] -= n;
    }
    return error ? 1 : head[0];
}

static int edit(int argc, char **argv, char **envp, const struct tr_io *io)
{
    char body[KC_ARGS - 3][KC_TEXT], *args[KC_ARGS];
    int i, n = 0, full = 0, input = 0;
    args[0] = argv[0];
    args[1] = argv[1];
    args[2] = 0;
    for (i = 2; i < argc; i++) {
        if (is(argv[i], "--full")) full++;
        else if (is(argv[i], "--stdin")) input++;
        else args[2] = argv[i];
    }
    if (argc != 5 || full != 1 || input != 1 || !args[2])
        return fail(io, "usage: systemctl edit --full --stdin UNIT < FILE\n");
    for (i = 0; i < KC_ARGS - 3; i++) {
        body[i][0] = 0;
        args[i + 3] = body[i];
    }
    for (;;) {
        char c;
        long got = tr_read(io, 0, &c, 1);
        if (got < 0) return fail(io, "edit: error reading unit\n");
        if (!got) break;
        if (!c || n >= (KC_ARGS - 3) * (KC_TEXT - 1))
            return fail(io, "edit: NUL or oversized unit\n");
        i = n / (KC_TEXT - 1);
        body[i][n % (KC_TEXT - 1)] = c;
        body[i][n % (KC_TEXT - 1) + 1] = 0;
        n++;
    }
    return exchange(KC_ARGS, args, envp, io);
}

int kc_run(int argc, char **argv, char **envp, const struct tr_io *io)
{
    char line[KC_TEXT], *args[2];
    int n = 0;
    if (argc > 1 && (is(argv[0], "kctl") || is(argv[0], "systemctl")) && is(argv[1], "edit"))
        return edit(argc, argv, envp, io);
    if (!is(argv[0], "systemd-cat")) return exchange(argc, argv, envp, io);
    if (argc != 1) return fail(io, "usage: systemd-cat < FILE\n");
    args[0] = argv[0];
    args[1] = line;
    for (;;) {
        char c;
        long got = tr_read(io, 0, &c, 1);
        if (got < 0) return fail(io, "systemd-cat: input error\n");
        if (!got || c == '\n') {
            int result;
            if (!got && !n) return 0;
            line[n] = 0;
            result = exchange(2, args, envp, io);
            if (result || !got) return result;
            n = 0;
        } else {
            if (!c || n >= KC_TEXT - 1) return fail(io, "systemd-cat: invalid or long line\n");
            line[n++] = c;
        }
    }
}
