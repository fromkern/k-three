/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef TRINITAS_KLIBC_H
#define TRINITAS_KLIBC_H
#define TR_WORD_MAX 3812798742493L
#define TR_WORD_MIN (-3812798742493L)
/* Abstract library status values, not guessed native Linux errno numbers. */
#define TR_EINVAL 1
#define TR_ERANGE 2
#define TR_ENOMEM 3
#define TR_ENOSYS 4
#define TR_EIO 5
#define TR_ARENA_BLOCKS 64
long tr_strlen(const char *text);
long tr_strnlen(const char *text, long capacity);
int tr_strcmp(const char *a, const char *b);
int tr_strncmp(const char *a, const char *b, long count);
int tr_strcpy_checked(char *out, long capacity, const char *text);
char *tr_memcpy(char *out, const char *input, long count);
char *tr_memmove(char *out, const char *input, long count);
char *tr_memset(char *out, int value, long count);
int tr_memcmp(const char *a, const char *b, long count);
int tr_parse_long(const char *text, long *value);
/* Returns characters written (excluding NUL) or a negative status. */
int tr_format_long(long value, char *out, long capacity);
struct tr_block { long offset; long length; int used; };
struct tr_arena {
    long *storage;
    long capacity;
    int count;
    struct tr_block blocks[TR_ARENA_BLOCKS];
};
int tr_arena_init(struct tr_arena *arena, long *storage, long capacity);
long *tr_alloc(struct tr_arena *arena, long count);
int tr_free(struct tr_arena *arena, long *allocation);
long *tr_calloc(struct tr_arena *arena, long count, long words_per_item);
long *tr_realloc(struct tr_arena *arena, long *allocation, long count);
long tr_arena_available(const struct tr_arena *arena);
/* Counts are character cells, not serialized octets. Short I/O remains visible. */
typedef long (*tr_reader)(void *context, long descriptor, char *buffer, long count);
typedef long (*tr_writer)(void *context, long descriptor, const char *buffer, long count);
struct tr_io { void *context; tr_reader read; tr_writer write; };
long tr_read(const struct tr_io *io, long descriptor, char *buffer, long count);
long tr_write(const struct tr_io *io, long descriptor, const char *buffer, long count);
long tr_write_all(const struct tr_io *io, long descriptor, const char *buffer, long count);
/* Explicit unavailable transport until real native Linux syscall ABI is frozen. */
int tr_native_io(struct tr_io *io);
/* Caller supplies verified argc/argv/envp from its platform startup contract. */
struct tr_startup { int argc; char **argv; char **envp; };
int tr_startup_validate(const struct tr_startup *startup, int argument_limit,
                         int environment_limit);
const char *tr_getenv(const struct tr_startup *startup, const char *name);
#endif
