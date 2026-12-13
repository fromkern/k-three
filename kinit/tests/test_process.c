/* SPDX-License-Identifier: EUPL-1.2 */
#define _POSIX_C_SOURCE 200809L
#include "process.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <time.h>

static void pause_short(void)
{
    struct timespec delay = {0, 1000000};
    nanosleep(&delay, NULL);
}

static void run(char *path, int expected_error, int expected_failed)
{
    struct ki_child child;
    char *args[] = {path, NULL};
    int result = 0, failed = 0, tries;
    assert(ki_process_spawn(&child, args) == 0);
    for (tries = 0; tries < 2000 && !result; ++tries) {
        result = ki_process_exec_result(&child);
        if (!result) pause_short();
    }
    assert(result == (expected_error ? -1 : 1));
    assert(child.exec_error == expected_error);
    result = 0;
    for (tries = 0; tries < 2000 && !result; ++tries) {
        result = ki_process_reap(&child, &failed);
        if (!result) pause_short();
    }
    assert(result == 1 && failed == expected_failed && child.pid == 0);
}

int main(void)
{
    long before, after;
    struct ki_child child;
    char *bad[] = {"relative", NULL};
    char *sleep_args[] = {"/bin/sleep", "10", NULL};
    int result = 0, failed, tries;
    assert(ki_process_clock(&before) == 0);
    run("/bin/true", 0, 0);
    run("/bin/false", 0, 1);
    run("/nonexistent-kinit-test-executable", ENOENT, 1);
    assert(ki_process_spawn(&child, bad) < 0 && errno == EINVAL);
    assert(ki_process_spawn(&child, sleep_args) == 0);
    assert(ki_process_signal(&child, 0) == 0);
    for (tries = 0; tries < 2000 && !result; ++tries) {
        result = ki_process_reap(&child, &failed);
        if (!result) pause_short();
    }
    assert(result == 1 && failed);
    child.pid = 1;
    assert(ki_process_signal(&child, 1) < 0);
    assert(ki_process_clock(&after) == 0 && after >= before);
    puts("host process: exec success/failure, exit, signal, reap, clock passed");
    return 0;
}
