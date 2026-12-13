/* SPDX-License-Identifier: EUPL-1.2 */
#include "lifecycle.h"

int main(void)
{
    struct ki_life s;
    struct ki_life_policy p;
    p.mode = KI_MODE_NOTIFY;
    p.restart = KI_RESTART_FAILURE;
    p.restart_delay = 10;
    p.restart_max_delay = 20;
    p.restart_window = 1000;
    p.restart_limit = 2;
    p.start_timeout = 30;
    p.stop_timeout = 10;
    if (ki_life_init(&s, &p) != 0) return 1;
    if (ki_life_start(&s, 0) != KI_ACTION_SPAWN) return 2;
    if (ki_life_spawn_result(&s, 7, 0) != 0) return 3;
    if (ki_life_tick(&s, 29) != 0) return 4;
    if (ki_life_tick(&s, 30) != KI_ACTION_TERM) return 5;
    if (ki_life_signal_result(&s, 1, 30) != 0) return 6;
    if (ki_life_tick(&s, 40) != KI_ACTION_KILL) return 7;
    if (ki_life_signal_result(&s, 1, 40) != 0) return 8;
    if (ki_life_reaped(&s, 7, 0, 40) != 0) return 9;
    if (s.state != KI_LIFE_BACKOFF || s.delay != 10) return 10;
    if (ki_life_tick(&s, 50) != KI_ACTION_SPAWN) return 11;
    if (ki_life_spawn_result(&s, -1, 50) != 0) return 12;
    if (s.delay != 20) return 13;
    if (ki_life_tick(&s, 70) != 0 || s.state != KI_LIFE_FAILED) return 14;
    if (ki_life_start(&s, 1000) != KI_ACTION_SPAWN) return 15;
    if (ki_life_stop(&s, 1, 1000) != KI_ACTION_SPAWN) return 16;
    if (ki_life_spawn_result(&s, 8, 1000) != KI_ACTION_TERM) return 17;
    if (ki_life_reaped(&s, 8, 0, 1000) != 0) return 18;
    if (s.state != KI_LIFE_INACTIVE) return 19;
    p.restart_delay = KI_TIME_MAX;
    p.restart_max_delay = KI_TIME_MAX;
    p.start_timeout = KI_TIME_MAX;
    p.stop_timeout = KI_TIME_MAX;
    p.restart_window = KI_TIME_MAX;
    if (ki_life_init(&s, &p) != 0) return 20;
    if (ki_life_start(&s, 0) != KI_ACTION_SPAWN) return 21;
    if (ki_life_spawn_result(&s, KI_TIME_MAX, 0) != 0) return 22;
    if (ki_life_tick(&s, KI_TIME_MAX) != KI_ACTION_TERM) return 23;
    if (ki_life_signal_result(&s, 1, KI_TIME_MAX) != 0) return 24;
    if (ki_life_reaped(&s, KI_TIME_MAX, 0, KI_TIME_MAX) != 0) return 25;
    if (s.delay != KI_TIME_MAX || s.pid != 0) return 26;
    if (ki_life_tick(&s, KI_TIME_MAX) != 0) return 27;
    if (ki_life_tick(&s, KI_TIME_MAX - 1) != KI_LIFE_CLOCK) return 28;
    if (ki_life_tick(&s, -KI_TIME_MAX) != KI_LIFE_INVALID) return 29;
    return 42;
}
