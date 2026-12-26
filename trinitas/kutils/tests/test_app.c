/* SPDX-License-Identifier: EUPL-1.2 */
#include "kutils_app.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct fixture {
    const char *input;
    long position;
    char output[1024];
    char error[1024];
    int out_count;
    int err_count;
    int opened;
    int closed;
    int reads;
    int read_error;
    int write_error;
    int close_error;
    int open_error;
};
static struct fixture fixture;
static struct ku_workspace workspace;
static struct ku_platform platform;
static char *empty_environment[] = {0};
static long read_input(void *context, long fd, char *out, long count)
{
    struct fixture *f = context;
    assert(fd == 0 || fd == 5);
    assert(fd || count == 1);
    f->reads++;
    if (f->read_error) return -TR_EIO;
    if (!count || !f->input[f->position]) return 0;
    long n = 0;
    while (n < count && n < 7 && f->input[f->position])
        out[n++] = f->input[f->position++];
    return n;
}
static long write_output(void *context, long fd, const char *text, long count)
{
    struct fixture *f = context;
    char *output = fd == 1 ? f->output : f->error;
    int *at = fd == 1 ? &f->out_count : &f->err_count;
    assert(fd == 1 || fd == 2);
    if (f->write_error || *at >= 1023) return -TR_EIO;
    if (!count) return 0;
    output[(*at)++] = text[0]; output[*at] = 0;
    return 1; /* Deliberate short transfer. */
}
static long open_input(void *context, const char *path)
{
    struct fixture *f = context;
    assert(!strcmp(path, "file"));
    f->opened++;
    return f->open_error ? -TR_EIO : 5;
}
static int close_input(void *context, long fd)
{
    struct fixture *f = context;
    assert(fd == 5);
    f->closed++;
    return f->close_error ? -TR_EIO : 0;
}
static void reset(const char *input)
{
    memset(&fixture, 0, sizeof(fixture));
    fixture.input = input;
    platform.io.context = &fixture;
    platform.io.read = read_input;
    platform.io.write = write_output;
    platform.file_context = &fixture;
    platform.open_input = open_input;
    platform.close_input = close_input;
}
static int run(int argc, char **argv)
{
    return ku_app(argc, argv, empty_environment, &platform, &workspace);
}
int main(void)
{
    char *echo[] = {"/bin/echo", "hello", "T27", 0};
    char *multi[] = {"kutils", "echo", "-n", "one", 0};
    char *yes[] = {"true", 0};
    char *no[] = {"false", 0};
    char *env[] = {"env", 0};
    char *environment[] = {"HOME=/", "NATIVE=T27", 0};
    char *cat[] = {"cat", "file", 0};
    char *literal[] = {"cat", "--", "file", 0};
    char *head[] = {"head", "-n", "1", 0};
    char *tail[] = {"tail", "-n", "1", 0};
    char *grep[] = {"grep", "two", 0};
    char *wc[] = {"wc", 0};
    char *clear[] = {"clear", 0};
    char *missing[] = {"ls", 0};
    char *overflow[] = {"head", "-n", "3812798742494", 0};
    char huge[KU_APP_TEXT + 1];
    char *bad[] = {"echo", huge, 0};
    reset(""); assert(!run(3, echo) && !strcmp(fixture.output, "hello T27\n"));
    reset(""); assert(!run(4, multi) && !strcmp(fixture.output, "one"));
    reset(""); platform.io.write = 0;
    assert(!run(1, yes) && run(1, no) == 1);
    assert(run(3, echo) == KU_APP_UNAVAILABLE);
    reset(""); assert(!ku_app(1, env, environment, &platform, &workspace));
    assert(!strcmp(fixture.output, "HOME=/\nNATIVE=T27\n"));
    reset("one two\nthree\n"); assert(!run(2, cat));
    assert(fixture.reads == 3); /* two short transfers and EOF */
    assert(fixture.opened == 1 && fixture.closed == 1 && !strcmp(fixture.output, fixture.input));
    reset("literal"); assert(!run(3, literal) && fixture.closed == 1);
    reset("one\ntwo\n"); assert(!run(3, head) && !strcmp(fixture.output, "one\n"));
    reset("one\ntwo\n"); assert(!run(3, tail) && !strcmp(fixture.output, "two\n"));
    reset("one\ntwo\n"); assert(!run(2, grep) && !strcmp(fixture.output, "two\n"));
    reset("one\n"); assert(run(2, grep) == 1);
    reset("one two\nthree\n"); assert(!run(1, wc) && !strcmp(fixture.output, "2 3 14\n"));
    reset(""); assert(!run(1, clear) && !strcmp(fixture.output, "\033[2J\033[H"));
    reset(""); assert(run(1, missing) == KU_APP_UNAVAILABLE && fixture.err_count);
    reset(""); assert(run(3, overflow) == 2);
    reset("x"); fixture.read_error = 1; assert(run(2, cat) == 1 && fixture.closed == 1);
    reset("x"); fixture.write_error = 1; assert(run(2, cat) == 1 && fixture.closed == 1);
    reset("x"); fixture.close_error = 1; assert(run(2, cat) == 1);
    reset("x"); fixture.open_error = 1; assert(run(2, cat) == 1 && !fixture.closed);
    reset("x"); platform.open_input = 0; assert(run(2, cat) == KU_APP_UNAVAILABLE);
    reset(""); memset(huge, 'x', sizeof(huge)); huge[sizeof(huge) - 1] = 0;
    assert(run(2, bad) == 2);
    assert(ku_app(KU_APP_ARGS + 1, echo, empty_environment, &platform, &workspace) == 2);
    assert(ku_app(1, yes, empty_environment, 0, &workspace) == 2);
    puts("host native-app frontend: dispatch, argc/envp, short I/O, streams, counts and failures passed");
    return 0;
}
