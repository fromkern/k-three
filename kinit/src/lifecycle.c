/* SPDX-License-Identifier: EUPL-1.2 */
#include "lifecycle.h"

static int ki_time(struct ki_life *life, long now)
{
    if (life == 0 || now < 0 || now > KI_TIME_MAX) return KI_LIFE_INVALID;
    if (now < life->last_now) return KI_LIFE_CLOCK;
    life->last_now = now;
    return 0;
}

int ki_life_init(struct ki_life *life, const struct ki_life_policy *p)
{
    if (life == 0 || p == 0) return KI_LIFE_INVALID;
    if (p->mode < KI_MODE_SIMPLE || p->mode > KI_MODE_NOTIFY ||
        p->restart < KI_RESTART_NO || p->restart > KI_RESTART_FAILURE ||
        p->restart_delay < 0 || p->restart_delay > KI_TIME_MAX ||
        p->restart_max_delay < p->restart_delay ||
        p->restart_max_delay > KI_TIME_MAX ||
        p->restart_window <= 0 || p->restart_window > KI_TIME_MAX ||
        p->restart_limit <= 0 || p->restart_limit > 1000000 ||
        p->start_timeout < 0 || p->start_timeout > KI_TIME_MAX ||
        p->stop_timeout <= 0 || p->stop_timeout > KI_TIME_MAX)
        return KI_LIFE_INVALID;
    life->policy.mode = p->mode;
    life->policy.restart = p->restart;
    life->policy.restart_delay = p->restart_delay;
    life->policy.restart_max_delay = p->restart_max_delay;
    life->policy.restart_window = p->restart_window;
    life->policy.restart_limit = p->restart_limit;
    life->policy.start_timeout = p->start_timeout;
    life->policy.stop_timeout = p->stop_timeout;
    life->state = KI_LIFE_INACTIVE;
    life->action = KI_ACTION_NONE;
    life->desired = 0;
    life->shutdown = 0;
    life->failures = 0;
    life->starts = 0;
    life->timed_out = 0;
    life->kill_sent = 0;
    life->last_result = 0;
    life->pid = 0;
    life->since = 0;
    life->window_since = 0;
    life->last_now = 0;
    life->delay = 0;
    return KI_ACTION_NONE;
}

static int ki_spawn(struct ki_life *life, long now)
{
    if (now - life->window_since >= life->policy.restart_window) {
        life->window_since = now;
        life->starts = 0;
    }
    if (life->starts >= life->policy.restart_limit) {
        life->state = KI_LIFE_FAILED;
        life->action = KI_ACTION_NONE;
        return KI_ACTION_NONE;
    }
    life->starts++;
    life->state = KI_LIFE_STARTING;
    life->action = KI_ACTION_SPAWN;
    life->since = now;
    life->timed_out = 0;
    life->kill_sent = 0;
    return life->action;
}

int ki_life_start(struct ki_life *life, long now)
{
    int r = ki_time(life, now);
    if (r < 0) return r;
    if (life->shutdown) return KI_LIFE_INVALID;
    if (life->state == KI_LIFE_STOPPING) return KI_LIFE_INVALID;
    life->desired = 1;
    if (life->pid != 0 || life->action != KI_ACTION_NONE ||
        life->state == KI_LIFE_BACKOFF) return life->action;
    return ki_spawn(life, now);
}

static int ki_finished(struct ki_life *life, int success, long now)
{
    int i;
    long delay;
    life->pid = 0;
    life->action = KI_ACTION_NONE;
    if (!life->desired || life->shutdown) {
        life->state = KI_LIFE_INACTIVE;
        return KI_ACTION_NONE;
    }
    if (life->policy.restart == KI_RESTART_ALWAYS ||
        (life->policy.restart == KI_RESTART_FAILURE && !success)) {
        if (!success && life->failures < 27) life->failures++;
        delay = life->policy.restart_delay;
        for (i = 1; i < life->failures; i++) {
            if (delay > life->policy.restart_max_delay / 2) {
                delay = life->policy.restart_max_delay;
                break;
            }
            delay = delay * 2;
        }
        life->delay = delay;
        life->since = now;
        life->state = KI_LIFE_BACKOFF;
    } else if (success) {
        life->state = KI_LIFE_COMPLETED;
    } else {
        life->state = KI_LIFE_FAILED;
    }
    return KI_ACTION_NONE;
}

int ki_life_spawn_result(struct ki_life *life, long pid, long now)
{
    int r = ki_time(life, now);
    if (r < 0) return r;
    if (life->action != KI_ACTION_SPAWN || pid > KI_TIME_MAX)
        return KI_LIFE_INVALID;
    life->action = KI_ACTION_NONE;
    if (pid <= 0) {
        life->last_result = 3;
        return ki_finished(life, 0, now);
    }
    life->pid = pid;
    life->since = now;
    if (!life->desired || life->shutdown) {
        life->state = KI_LIFE_STOPPING;
        life->action = KI_ACTION_TERM;
    } else if (life->policy.mode == KI_MODE_SIMPLE) {
        life->state = KI_LIFE_RUNNING;
    } else {
        life->state = KI_LIFE_STARTING;
    }
    return life->action;
}

int ki_life_ready(struct ki_life *life, long pid, long now)
{
    int r = ki_time(life, now);
    if (r < 0) return r;
    if (life->state != KI_LIFE_STARTING || life->pid == 0 ||
        life->pid != pid || life->policy.mode != KI_MODE_NOTIFY)
        return KI_LIFE_INVALID;
    life->state = KI_LIFE_RUNNING;
    life->since = now;
    return KI_ACTION_NONE;
}

int ki_life_reaped(struct ki_life *life, long pid, int success, long now)
{
    int r = ki_time(life, now);
    if (r < 0) return r;
    if (pid <= 0 || pid != life->pid || (success != 0 && success != 1))
        return KI_LIFE_INVALID;
    if (life->timed_out) {
        success = 0;
        life->last_result = 2;
    } else {
        life->last_result = !success;
    }
    return ki_finished(life, success, now);
}

int ki_life_stop(struct ki_life *life, int shutdown, long now)
{
    int r = ki_time(life, now);
    if (r < 0) return r;
    if (shutdown != 0 && shutdown != 1) return KI_LIFE_INVALID;
    life->desired = 0;
    if (shutdown) life->shutdown = 1;
    if (life->state == KI_LIFE_STOPPING) return life->action;
    if (life->pid != 0 || life->action == KI_ACTION_SPAWN) {
        life->state = KI_LIFE_STOPPING;
        life->since = now;
        if (life->pid != 0) life->action = KI_ACTION_TERM;
    } else {
        life->state = KI_LIFE_INACTIVE;
        life->action = KI_ACTION_NONE;
    }
    return life->action;
}

int ki_life_signal_result(struct ki_life *life, int delivered, long now)
{
    int r = ki_time(life, now);
    if (r < 0) return r;
    if ((delivered != 0 && delivered != 1) ||
        (life->action != KI_ACTION_TERM && life->action != KI_ACTION_KILL))
        return KI_LIFE_INVALID;
    if (life->action == KI_ACTION_KILL) life->kill_sent = delivered;
    if (!delivered) life->last_result = 4;
    life->since = now;
    life->action = KI_ACTION_NONE;
    return KI_ACTION_NONE;
}

int ki_life_tick(struct ki_life *life, long now)
{
    int r = ki_time(life, now);
    if (r < 0) return r;
    if (life->action != KI_ACTION_NONE) return life->action;
    if (life->state == KI_LIFE_BACKOFF &&
        now - life->since >= life->delay) return ki_spawn(life, now);
    if (life->state == KI_LIFE_STARTING && life->policy.start_timeout > 0 &&
        now - life->since >= life->policy.start_timeout) {
        life->timed_out = 1;
        life->state = KI_LIFE_STOPPING;
        life->since = now;
        life->action = KI_ACTION_TERM;
    } else if (life->state == KI_LIFE_STOPPING && life->pid != 0 &&
               !life->kill_sent && now - life->since >= life->policy.stop_timeout) {
        life->action = KI_ACTION_KILL;
    } else if (life->state == KI_LIFE_RUNNING &&
               now - life->since >= life->policy.restart_window) {
        life->failures = 0;
    }
    return life->action;
}
