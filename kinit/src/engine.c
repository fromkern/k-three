/* SPDX-License-Identifier: EUPL-1.2 */
#include "engine.h"

static int ki_engine_error(struct ki_config_error *error)
{
    const char *message = "invalid engine service policy or arguments";
    int i = 0;
    if (error) {
        error->line = 0;
        error->code = KI_E_BOUND;
        while (message[i]) { error->message[i] = message[i]; i++; }
        error->message[i] = 0;
    }
    return -1;
}

int ki_engine_init(struct ki_engine *e, const struct ki_service *s,
                   int count, const char *target, struct ki_config_error *error)
{
    int i;
    struct ki_life_policy p;
    if (!e || !s || count <= 0 || count > KI_MAX_SERVICES) return ki_engine_error(error);
    if (ki_order(s, count, target, e->order, &e->selected, error) < 0) return -1;
    e->services = s;
    e->count = count;
    e->shutdown = 0;
    for (i = 0; i < count; i++) {
        e->begun[i] = 0;
        e->blocked[i] = 0;
        if (s[i].type < KI_SIMPLE || s[i].type > KI_TARGET ||
            s[i].restart < KI_CONFIG_RESTART_NO || s[i].restart > KI_CONFIG_RESTART_ALWAYS ||
            s[i].restart_limit < 1 || s[i].restart_limit > 1000000)
            return ki_engine_error(error);
        p.mode = s[i].type == KI_ONESHOT ? KI_MODE_ONESHOT : KI_MODE_SIMPLE;
        p.restart = KI_RESTART_NO;
        if (s[i].restart == KI_CONFIG_RESTART_ALWAYS) p.restart = KI_RESTART_ALWAYS;
        if (s[i].restart == KI_CONFIG_RESTART_FAILURE) p.restart = KI_RESTART_FAILURE;
        p.restart_delay = s[i].restart_delay;
        p.restart_max_delay = KI_TIME_MAX;
        p.restart_limit = (int)s[i].restart_limit;
        p.restart_window = s[i].restart_window;
        p.start_timeout = s[i].start_timeout;
        p.stop_timeout = s[i].stop_timeout;
        if (ki_life_init(&e->life[i], &p) < 0) return ki_engine_error(error);
    }
    return 0;
}

static int ki_selected(struct ki_engine *e, int index)
{
    int n;
    for (n = 0; n < e->selected; n++) if (e->order[n] == index) return 1;
    return 0;
}

/* -1 terminal failed dependency, 0 waiting, 1 satisfied. */
static int ki_dependencies(struct ki_engine *e, int i)
{
    int n, j, state;
    const struct ki_service *s = &e->services[i];
    for (n = 0; n < s->requires_count; n++) {
        j = ki_service_index(e->services, e->count, s->requires[n]);
        if (j < 0 || e->blocked[j]) return -1;
        state = e->life[j].state;
        if (state == KI_LIFE_FAILED ||
            (state == KI_LIFE_COMPLETED && e->services[j].type == KI_SIMPLE)) return -1;
        if (state != KI_LIFE_RUNNING && state != KI_LIFE_COMPLETED) return 0;
    }
    for (n = 0; n < s->after_count; n++) {
        j = ki_service_index(e->services, e->count, s->after[n]);
        if (j >= 0 && ki_selected(e, j)) {
            state = e->life[j].state;
            if (!e->begun[j] || state == KI_LIFE_STARTING) return 0;
        }
    }
    return 1;
}

int ki_engine_next(struct ki_engine *e, long now, int *service)
{
    int n, i, action, deps;
    if (!e || !service || now < 0 || now > KI_TIME_MAX) return -1;
    *service = -1;
    for (n = 0; n < e->selected; n++) {
        i = e->order[e->shutdown ? e->selected - 1 - n : n];
        if (e->shutdown) {
            action = ki_life_stop(&e->life[i], 1, now);
            if (action < 0) return action;
            if (action == KI_ACTION_NONE) action = ki_life_tick(&e->life[i], now);
            /* Wait until this dependent is actually reaped before its providers. */
            if (action || e->life[i].pid) {
                *service = i;
                return action;
            }
            continue;
        }
        deps = ki_dependencies(e, i);
        if (deps < 0) {
            e->blocked[i] = 1;
            action = ki_life_stop(&e->life[i], 0, now);
            if (action < 0) return action;
            if (!action) action = ki_life_tick(&e->life[i], now);
            if (action) { *service = i; return action; }
            continue;
        }
        if (e->blocked[i]) continue;
        if (!e->begun[i] && deps == 1) {
            e->begun[i] = 1;
            if (e->services[i].type == KI_TARGET) {
                e->life[i].state = KI_LIFE_COMPLETED;
                continue;
            }
            action = ki_life_start(&e->life[i], now);
        } else {
            action = ki_life_tick(&e->life[i], now);
        }
        if (action) { *service = i; return action; }
    }
    return KI_ACTION_NONE;
}

int ki_engine_shutdown(struct ki_engine *e)
{
    if (!e) return -1;
    e->shutdown = 1;
    return 0;
}
