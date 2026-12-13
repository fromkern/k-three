/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef KINIT_LIFECYCLE_H
#define KINIT_LIFECYCLE_H

#define KI_TIME_MAX 3812798742493L
#define KI_LIFE_INACTIVE 0
#define KI_LIFE_STARTING 1
#define KI_LIFE_RUNNING 2
#define KI_LIFE_STOPPING 3
#define KI_LIFE_BACKOFF 4
#define KI_LIFE_COMPLETED 5
#define KI_LIFE_FAILED 6

#define KI_MODE_SIMPLE 0
#define KI_MODE_ONESHOT 1
#define KI_MODE_NOTIFY 2
#define KI_RESTART_NO 0
#define KI_RESTART_ALWAYS 1
#define KI_RESTART_FAILURE 2

#define KI_ACTION_NONE 0
#define KI_ACTION_SPAWN 1
#define KI_ACTION_TERM 2
#define KI_ACTION_KILL 3
#define KI_LIFE_INVALID -1
#define KI_LIFE_CLOCK -2

struct ki_life_policy {
    int mode;
    int restart;
    long restart_delay;
    long restart_max_delay;
    long restart_window;
    int restart_limit;
    long start_timeout;
    long stop_timeout;
};

struct ki_life {
    struct ki_life_policy policy;
    int state;
    int action;
    int desired;
    int shutdown;
    int failures;
    int starts;
    int timed_out;
    int kill_sent;
    int last_result;
    long pid;
    long since;
    long window_since;
    long last_now;
    long delay;
};

/* All event functions return an action >= 0 or an error < 0. An action
 * stays pending until its matching result function acknowledges it. */
int ki_life_init(struct ki_life *life, const struct ki_life_policy *policy);
int ki_life_start(struct ki_life *life, long now);
int ki_life_spawn_result(struct ki_life *life, long pid, long now);
int ki_life_ready(struct ki_life *life, long pid, long now);
int ki_life_reaped(struct ki_life *life, long pid, int success, long now);
int ki_life_stop(struct ki_life *life, int shutdown, long now);
int ki_life_signal_result(struct ki_life *life, int delivered, long now);
int ki_life_tick(struct ki_life *life, long now);

#endif
