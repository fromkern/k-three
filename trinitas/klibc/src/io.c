/* SPDX-License-Identifier: EUPL-1.2 */
#include "trklibc.h"
long tr_read(const struct tr_io *io, long descriptor, char *buffer, long count)
{
    long result;
    if (!io || descriptor < 0 || descriptor > TR_WORD_MAX || count < 0 ||
        count > TR_WORD_MAX || (!buffer && count)) return -TR_EINVAL;
    if (!io->read) return -TR_ENOSYS;
    result = io->read(io->context, descriptor, buffer, count);
    return result > count ? -TR_EIO : result;
}
long tr_write(const struct tr_io *io, long descriptor, const char *buffer, long count)
{
    long result;
    if (!io || descriptor < 0 || descriptor > TR_WORD_MAX || count < 0 ||
        count > TR_WORD_MAX || (!buffer && count)) return -TR_EINVAL;
    if (!io->write) return -TR_ENOSYS;
    result = io->write(io->context, descriptor, buffer, count);
    return result > count ? -TR_EIO : result;
}
long tr_write_all(const struct tr_io *io, long descriptor, const char *buffer, long count)
{
    long position = 0;
    long result;
    if (!io || descriptor < 0 || descriptor > TR_WORD_MAX || count < 0 ||
        count > TR_WORD_MAX || (!buffer && count)) return -TR_EINVAL;
    while (position < count) {
        result = tr_write(io, descriptor, buffer + position, count - position);
        if (result < 0) return result;
        if (!result) return -TR_EIO;
        position += result;
    }
    return position;
}
#ifndef TRINITAS_LINUX
int tr_native_io(struct tr_io *io)
{
    if (!io) return -TR_EINVAL;
    io->context = 0;
    io->read = 0;
    io->write = 0;
    return -TR_ENOSYS;
}
#endif
int tr_startup_validate(const struct tr_startup *s, int argument_limit, int environment_limit)
{
    int i;
    if (!s || argument_limit < 0 || environment_limit < 0 || s->argc < 0 ||
        s->argc > argument_limit || !s->argv || !s->envp) return -TR_EINVAL;
    for (i = 0; i < s->argc; i++) if (!s->argv[i]) return -TR_EINVAL;
    if (s->argv[s->argc]) return -TR_EINVAL;
    for (i = 0; i <= environment_limit; i++) if (!s->envp[i]) return 0;
    return -TR_ERANGE;
}
const char *tr_getenv(const struct tr_startup *s, const char *name)
{
    long length;
    int i;
    if (!s || !s->envp || !name || !name[0]) return 0;
    length = tr_strlen(name);
    for (i = 0; name[i]; i++) if (name[i] == '=') return 0;
    for (i = 0; s->envp[i]; i++) {
        if (!tr_strncmp(s->envp[i], name, length) && s->envp[i][length] == '=')
            return s->envp[i] + length + 1;
    }
    return 0;
}
