/* SPDX-License-Identifier: EUPL-1.2 */
#include <assert.h>
#include <stdio.h>
#include "lifecycle.h"

static struct ki_life_policy policy(void)
{
    struct ki_life_policy p = { KI_MODE_SIMPLE, KI_RESTART_FAILURE,
                               10, 80, 1000, 4, 50, 20 };
    return p;
}

static void simple_lifecycle(void)
{
    struct ki_life s;
    struct ki_life_policy p = policy();
    assert(ki_life_init(&s, &p) == 0);
    assert(s.state == KI_LIFE_INACTIVE && s.pid == 0);
    assert(ki_life_start(&s, 5) == KI_ACTION_SPAWN);
    assert(ki_life_tick(&s, 6) == KI_ACTION_SPAWN);
    assert(ki_life_spawn_result(&s, 12, 6) == 0);
    assert(s.state == KI_LIFE_RUNNING);
    assert(ki_life_start(&s, 7) == 0 && s.pid == 12);
    assert(ki_life_reaped(&s, 13, 0, 8) == KI_LIFE_INVALID);
    assert(s.pid == 12);
    assert(ki_life_reaped(&s, 12, 1, 8) == 0);
    assert(s.state == KI_LIFE_COMPLETED && s.pid == 0);
}

static void failed_spawn_and_backoff(void)
{
    struct ki_life s;
    struct ki_life_policy p = policy();
    int i;
    long t = 0;
    long delays[] = { 10, 20, 40, 80 };
    assert(ki_life_init(&s, &p) == 0);
    assert(ki_life_start(&s, t) == KI_ACTION_SPAWN);
    for (i = 0; i < 4; i++) {
        assert(ki_life_spawn_result(&s, -1, t) == 0);
        assert(s.state == KI_LIFE_BACKOFF && s.delay == delays[i]);
        assert(ki_life_tick(&s, t + delays[i] - 1) == 0);
        t += delays[i];
        assert(ki_life_tick(&s, t) == (i == 3 ? 0 : KI_ACTION_SPAWN));
    }
    assert(s.state == KI_LIFE_FAILED && s.starts == 4);
    assert(ki_life_start(&s, 999) == 0 && s.state == KI_LIFE_FAILED);
    assert(ki_life_start(&s, 1000) == KI_ACTION_SPAWN);
    assert(s.starts == 1);
}

static void timeout_and_shutdown(void)
{
    struct ki_life s;
    struct ki_life_policy p = policy();
    p.mode = KI_MODE_NOTIFY;
    assert(ki_life_init(&s, &p) == 0);
    assert(ki_life_start(&s, 0) == KI_ACTION_SPAWN);
    assert(ki_life_spawn_result(&s, 8, 0) == 0);
    assert(ki_life_tick(&s, 49) == 0);
    assert(ki_life_tick(&s, 50) == KI_ACTION_TERM);
    assert(s.state == KI_LIFE_STOPPING && s.timed_out);
    assert(ki_life_signal_result(&s, 1, 50) == 0);
    assert(ki_life_tick(&s, 69) == 0);
    assert(ki_life_tick(&s, 70) == KI_ACTION_KILL);
    assert(ki_life_signal_result(&s, 1, 70) == 0);
    assert(ki_life_tick(&s, 100) == 0 && s.pid == 8);
    assert(ki_life_reaped(&s, 8, 1, 100) == 0);
    assert(s.state == KI_LIFE_BACKOFF && s.last_result == 2);
    assert(ki_life_stop(&s, 1, 101) == 0);
    assert(s.state == KI_LIFE_INACTIVE);
    assert(ki_life_start(&s, 102) == KI_LIFE_INVALID);
}

static void readiness_and_oneshot(void)
{
    struct ki_life s;
    struct ki_life_policy p = policy();
    p.mode = KI_MODE_NOTIFY;
    assert(ki_life_init(&s, &p) == 0);
    assert(ki_life_start(&s, 0) == KI_ACTION_SPAWN);
    assert(ki_life_spawn_result(&s, 1, 0) == 0);
    assert(ki_life_ready(&s, 2, 2) == KI_LIFE_INVALID);
    assert(ki_life_ready(&s, 1, 3) == 0);
    assert(s.state == KI_LIFE_RUNNING);
    assert(ki_life_tick(&s, 60) == 0);
    assert(ki_life_ready(&s, 1, 61) == KI_LIFE_INVALID);
    p.mode = KI_MODE_ONESHOT;
    p.restart = KI_RESTART_NO;
    assert(ki_life_init(&s, &p) == 0);
    assert(ki_life_start(&s, 0) == KI_ACTION_SPAWN);
    assert(ki_life_spawn_result(&s, 3, 0) == 0);
    assert(s.state == KI_LIFE_STARTING);
    assert(ki_life_ready(&s, 3, 0) == KI_LIFE_INVALID);
    assert(ki_life_reaped(&s, 3, 1, 1) == 0);
    assert(s.state == KI_LIFE_COMPLETED);
    assert(ki_life_start(&s, 2) == KI_ACTION_SPAWN);
    assert(ki_life_spawn_result(&s, 4, 2) == 0);
    assert(ki_life_reaped(&s, 4, 0, 3) == 0);
    assert(s.state == KI_LIFE_FAILED);
}

static void stop_races_and_signal_failure(void)
{
    struct ki_life s;
    struct ki_life_policy p = policy();
    p.restart = KI_RESTART_ALWAYS;
    assert(ki_life_init(&s, &p) == 0);
    assert(ki_life_start(&s, 0) == KI_ACTION_SPAWN);
    assert(ki_life_stop(&s, 1, 0) == KI_ACTION_SPAWN);
    assert(ki_life_spawn_result(&s, 7, 1) == KI_ACTION_TERM);
    assert(ki_life_start(&s, 1) == KI_LIFE_INVALID);
    assert(ki_life_signal_result(&s, 0, 1) == 0 && s.last_result == 4);
    assert(ki_life_tick(&s, 21) == KI_ACTION_KILL);
    assert(ki_life_signal_result(&s, 0, 21) == 0);
    assert(ki_life_tick(&s, 40) == 0);
    assert(ki_life_tick(&s, 41) == KI_ACTION_KILL);
    assert(ki_life_reaped(&s, 7, 0, 42) == 0);
    assert(s.state == KI_LIFE_INACTIVE && s.action == 0);
    assert(ki_life_tick(&s, 1000) == 0);
    assert(ki_life_init(&s, &p) == 0);
    assert(ki_life_start(&s, 0) == KI_ACTION_SPAWN);
    assert(ki_life_stop(&s, 0, 0) == KI_ACTION_SPAWN);
    assert(ki_life_spawn_result(&s, -1, 0) == 0);
    assert(s.state == KI_LIFE_INACTIVE);
}

static void boundaries_and_validation(void)
{
    struct ki_life s;
    struct ki_life_policy p = policy();
    assert(ki_life_init(0, &p) == KI_LIFE_INVALID);
    assert(ki_life_init(&s, 0) == KI_LIFE_INVALID);
    assert(ki_life_tick(0, 0) == KI_LIFE_INVALID);
    p.restart_delay = KI_TIME_MAX;
    p.restart_max_delay = KI_TIME_MAX;
    p.restart_window = KI_TIME_MAX;
    p.start_timeout = KI_TIME_MAX;
    p.stop_timeout = KI_TIME_MAX;
    p.mode = KI_MODE_NOTIFY;
    assert(ki_life_init(&s, &p) == 0);
    assert(ki_life_start(&s, 0) == KI_ACTION_SPAWN);
    assert(ki_life_spawn_result(&s, KI_TIME_MAX, 0) == 0);
    assert(ki_life_tick(&s, KI_TIME_MAX) == KI_ACTION_TERM);
    assert(ki_life_signal_result(&s, 1, KI_TIME_MAX) == 0);
    assert(ki_life_reaped(&s, KI_TIME_MAX, 0, KI_TIME_MAX) == 0);
    assert(ki_life_tick(&s, KI_TIME_MAX) == 0 && s.state == KI_LIFE_BACKOFF);
    assert(ki_life_tick(&s, KI_TIME_MAX - 1) == KI_LIFE_CLOCK);
    assert(ki_life_tick(&s, KI_TIME_MAX + 1) == KI_LIFE_INVALID);
    assert(ki_life_tick(&s, -1) == KI_LIFE_INVALID);
    p.restart_max_delay = KI_TIME_MAX - 1;
    assert(ki_life_init(&s, &p) == KI_LIFE_INVALID);
    p = policy(); p.restart_limit = 0;
    assert(ki_life_init(&s, &p) == KI_LIFE_INVALID);
    p = policy(); p.stop_timeout = 0;
    assert(ki_life_init(&s, &p) == KI_LIFE_INVALID);
    p = policy(); p.mode = 3;
    assert(ki_life_init(&s, &p) == KI_LIFE_INVALID);
}

static void storm_and_backoff_cap(void)
{
    struct ki_life s;
    struct ki_life_policy p = policy();
    long t = 0;
    int i;
    p.restart_limit = 100;
    p.restart_max_delay = 30;
    assert(ki_life_init(&s, &p) == 0);
    for (i = 0; i < 35; i++) {
        assert((i == 0 ? ki_life_start(&s, t) : ki_life_tick(&s, t)) == KI_ACTION_SPAWN);
        assert(ki_life_spawn_result(&s, -1, t) == 0);
        assert(s.delay == (i == 0 ? 10 : i == 1 ? 20 : 30));
        t += s.delay;
    }
    assert(s.failures == 27);
    p = policy(); p.restart = KI_RESTART_ALWAYS; p.restart_delay = 0;
    assert(ki_life_init(&s, &p) == 0);
    for (i = 0; i < 4; i++) {
        assert((i == 0 ? ki_life_start(&s, 0) : ki_life_tick(&s, 0)) == KI_ACTION_SPAWN);
        assert(ki_life_spawn_result(&s, 9, 0) == 0);
        assert(ki_life_reaped(&s, 9, 1, 0) == 0);
    }
    assert(ki_life_tick(&s, 0) == 0 && s.state == KI_LIFE_FAILED);
}

int main(void)
{
    simple_lifecycle();
    failed_spawn_and_backoff();
    timeout_and_shutdown();
    readiness_and_oneshot();
    stop_races_and_signal_failure();
    boundaries_and_validation();
    storm_and_backoff_cap();
    puts("host lifecycle: 7 scenario groups passed");
    return 0;
}
