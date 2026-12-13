/* SPDX-License-Identifier: EUPL-1.2 */
#include "engine.h"
static struct ki_service service[1];
static struct ki_engine engine;
static struct ki_config_error error;
int main(void)
{
    const char *text = "[Service]\nName=a\nExec=/a\nEnabled=true\n";
    int n = 0;
    int index;
    while (text[n]) n++;
    if (ki_parse_service(text, n, service, &error)) return -1;
    if (ki_engine_init(&engine, service, 1, 0, &error)) return -2;
    if (ki_engine_next(&engine, 0, &index) != KI_ACTION_SPAWN || index != 0) return -3;
    if (ki_life_spawn_result(&engine.life[0], 10, 0)) return -4;
    if (ki_engine_shutdown(&engine)) return -5;
    if (ki_engine_next(&engine, 1, &index) != KI_ACTION_TERM) return -6;
    if (ki_life_signal_result(&engine.life[0], 1, 1)) return -7;
    if (ki_life_reaped(&engine.life[0], 10, 1, 2)) return -8;
    if (ki_engine_next(&engine, 2, &index)) return -9;
    return 42;
}
