/* SPDX-License-Identifier: EUPL-1.2 */
#include "engine.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static struct ki_service services[4];
static struct ki_engine engine;
static struct ki_config_error error;
static void parse(int index, const char *text)
{
    assert(ki_parse_service(text, (int)strlen(text), &services[index], &error) == 0);
}
static void setup(void)
{
    parse(0, "[Service]\nName=fs\nExec=/bin/true\nType=oneshot\nEnabled=true\n");
    parse(1, "[Service]\nName=console\nExec=/bin/sleep 10\nRequires=fs\nAfter=fs\nEnabled=true\n");
    parse(2, "[Service]\nName=independent\nExec=/bin/true\nEnabled=true\n");
    assert(ki_engine_init(&engine, services, 3, 0, &error) == 0);
}
int main(void)
{
    int i, action, fs = 0, independent = 0;
    setup();
    action = ki_engine_next(&engine, 0, &i);
    assert(action == KI_ACTION_SPAWN);
    /* Independent work may run while the oneshot prerequisite is pending. */
    while (action == KI_ACTION_SPAWN) {
        assert(i != 1);
        if (i == 0) fs++;
        if (i == 2) independent++;
        assert(ki_life_spawn_result(&engine.life[i], i + 10, 0) == 0);
        action = ki_engine_next(&engine, 0, &i);
    }
    assert(fs == 1 && independent == 1);
    assert(ki_life_reaped(&engine.life[0], 10, 1, 1) == 0);
    assert(ki_engine_next(&engine, 1, &i) == KI_ACTION_SPAWN && i == 1);
    assert(ki_life_spawn_result(&engine.life[1], 11, 1) == 0);
    assert(ki_engine_shutdown(&engine) == 0);
    action = ki_engine_next(&engine, 2, &i);
    assert(action == KI_ACTION_TERM);
    assert(ki_life_signal_result(&engine.life[i], 1, 2) == 0);
    /* Providers cannot stop before the selected dependent is reaped. */
    assert(ki_engine_next(&engine, 2, &i) == KI_ACTION_NONE);
    assert(ki_life_reaped(&engine.life[i], engine.life[i].pid, 1, 3) == 0);
    action = ki_engine_next(&engine, 3, &i);
    assert(action == KI_ACTION_TERM);
    assert(ki_life_signal_result(&engine.life[i], 1, 3) == 0);
    assert(ki_life_reaped(&engine.life[i], engine.life[i].pid, 1, 4) == 0);
    assert(ki_engine_next(&engine, 4, &i) == KI_ACTION_NONE);
    setup();
    assert(ki_life_start(&engine.life[0], 0) == KI_ACTION_SPAWN);
    engine.begun[0] = 1;
    assert(ki_life_spawn_result(&engine.life[0], 0, 0) == KI_ACTION_NONE);
    action = ki_engine_next(&engine, 1, &i);
    assert(engine.blocked[1] && action == KI_ACTION_SPAWN && i == 2);
    assert(ki_engine_next(&engine, -1, &i) < 0);
    services[0].restart_limit = KI_T27_MAX;
    assert(ki_engine_init(&engine, services, 3, 0, &error) < 0 && error.code == KI_E_BOUND);
    puts("host engine: dependency readiness, parallel actions, failure isolation, reverse shutdown passed");
    return 0;
}
