/* SPDX-License-Identifier: EUPL-1.2 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "config.h"
static struct ki_service units[KI_MAX_SERVICES];
static struct ki_config_error error;
static int cases;
static int parse(const char *s, struct ki_service *unit)
{
    cases++;
    return ki_parse_service(s, (int)strlen(s), unit, &error);
}
static void reject(const char *s, int code, int line)
{
    assert(parse(s, &units[0]) == -1);
    assert(error.code == code);
    assert(error.line == line);
    assert(error.message[0]);
}
int main(void)
{
    int order[KI_MAX_SERVICES];
    int count;
    char huge[KI_LINE_CAP + 20];
    char nul[] = "[Service]\nName=a\nExec=/bin/a\n";
    assert(!parse("# comment\n[Service]\nName=console\nExec=/bin/kbox sh 'two words' \"\" a\\ b ;\nType=simple\nRestart=always\nRestartDelay=1000\nAfter=local-fs\nRequires=devfs\nEnabled=true\n", &units[0]));
    assert(units[0].argc == 6 && !strcmp(units[0].args[2], "two words"));
    assert(!strcmp(units[0].args[3], "") && !strcmp(units[0].args[4], "a b"));
    assert(!strcmp(units[0].args[5], ";") && units[0].restart == KI_CONFIG_RESTART_ALWAYS);
    assert(!parse(" [Service] \r\n Name = a \n Exec = /bin/a \n", &units[0]));
    assert(units[0].enabled == -1);
    assert(!parse("[Service]\nName=a\nExec=/a\nRestartDelay=3812798742493", &units[0]));
    assert(units[0].restart_delay == KI_T27_MAX);
    reject("[Service]\nName=a\nExec=/a\nRestartDelay=3812798742494", KI_E_BOUND, 4);
    reject("[Service]\nName=a\nExec=/a\nRestartDelay=999999999999999999999999", KI_E_BOUND, 4);
    reject("[Service]\nName=a\nExec=/a\nRestartDelay=-1", KI_E_BOUND, 4);
    reject("[Service]\nName=a\nExec=/a\nRestartLimit=0", KI_E_BOUND, 4);
    reject("[Service]\nName=a\nExec=/a\nRestartLimit=1000001", KI_E_BOUND, 4);
    reject("[Service]\nName=a\nExec=/a\nStopTimeout=0", KI_E_BOUND, 4);
    reject("[Service]\nName=.bad\nExec=/a", KI_E_BOUND, 2);
    reject("[Service]\nName=a\nName=b\nExec=/a", KI_E_DUPLICATE, 3);
    reject("[Service]\nName=a\nExec=/a\nBogus=true", KI_E_SYNTAX, 4);
    reject("[Service]\nName=a\nExec=/a\nEnabled=maybe", KI_E_SYNTAX, 4);
    reject("[Service]\nName=a\nExec=/a\nRestart=sometimes", KI_E_SYNTAX, 4);
    reject("[Service]\nName=a\nExec=/a\nType=notify", KI_E_SYNTAX, 4);
    reject("[Service]\nName=a\nExec=/a\nAfter=b b", KI_E_BOUND, 4);
    reject("[Service]\nName=a\nExec=/a\nAfter=b c d e f g h i j", KI_E_BOUND, 4);
    reject("[Service]\nName=a/b\nExec=/a", KI_E_BOUND, 2);
    reject("[Service]\nName=a\nExec=a", KI_E_BOUND, 3);
    reject("[Service]\nName=a\nExec=/a 'unterminated", KI_E_BOUND, 3);
    reject("[Service]\nName=a\nExec=/a " "\\", KI_E_BOUND, 3);
    reject("[Service]\nName=a\nExec=/a 1 2 3 4 5 6 7 8 9 10 11 12", KI_E_BOUND, 3);
    reject("[Service]\nName=a", KI_E_MISSING, 2);
    reject("[Target]\nName=a\nExec=/a", KI_E_SYNTAX, 3);
    reject("[Target]\nName=a\nType=simple", KI_E_MISSING, 3);
    reject("Name=a", KI_E_SYNTAX, 1);
    reject("[Other]", KI_E_SYNTAX, 1);
    reject("[Service]\n[Service]", KI_E_DUPLICATE, 2);
    reject("[Service]\nName a", KI_E_SYNTAX, 2);
    memset(huge, 'x', sizeof(huge)); huge[sizeof(huge)-1] = 0;
    reject(huge, KI_E_BOUND, 1);
    nul[12] = 0;
    assert(ki_parse_service(nul, (int)sizeof(nul)-1, &units[0], &error) == -1);
    assert(ki_parse_service("", -1, &units[0], &error) == -1);
    assert(ki_parse_service("", KI_CONFIG_CAP+1, &units[0], &error) == -1);
    assert(ki_parse_service("", 0, 0, &error) == -1);
    assert(!parse("[Target]\nName=multi-user.target\nRequires=a b\nWants=optional\nEnabled=true", &units[0]));
    assert(!parse("[Service]\nName=b\nExec=/b\nAfter=a", &units[1]));
    assert(!parse("[Service]\nName=a\nExec=/a\nType=oneshot\nEnabled=false", &units[2]));
    assert(!ki_order(units, 3, 0, order, &count, &error));
    assert(count == 3 && order[0] == 2 && order[1] == 1 && order[2] == 0);
    ki_shutdown_order(order, count);
    assert(order[0] == 0 && order[1] == 1 && order[2] == 2);
    assert(!ki_order(units, 3, "a", order, &count, &error));
    assert(count == 1 && order[0] == 2);
    assert(ki_order(units, 2, 0, order, &count, &error) == -1 && error.code == KI_E_MISSING);
    assert(ki_order(units, 3, "absent", order, &count, &error) == -1 && !count);
    assert(!parse("[Service]\nName=a\nExec=/a\nRequires=b", &units[2]));
    assert(ki_order(units, 3, 0, order, &count, &error) == -1 && error.code == KI_E_CYCLE && !count);
    assert(!parse("[Service]\nName=a\nExec=/a\nAfter=a\nEnabled=true", &units[2]));
    assert(ki_order(units, 3, "a", order, &count, &error) == -1 && error.code == KI_E_CYCLE);
    assert(!parse("[Service]\nName=a\nExec=/a\nAfter=missing", &units[2]));
    assert(!ki_order(units, 3, "a", order, &count, &error) && count == 1);
    assert(!parse("[Service]\nName=a\nExec=/a\nEnabled=true", &units[0]));
    assert(ki_order(units, 3, "a", order, &count, &error) == -1 && error.code == KI_E_DUPLICATE);
    assert(ki_order(units, KI_MAX_SERVICES+1, 0, order, &count, &error) == -1);
    assert(!ki_order(units, 0, 0, order, &count, &error) && !count);
    /* Exhaust the fixed registry without allocating memory. Input order is
     * reversed to check that ties follow names rather than file discovery. */
    for (int i = 0; i < KI_MAX_SERVICES; i++) {
        char text[128];
        snprintf(text, sizeof(text), "[Service]\nName=s%02d\nExec=/a\nEnabled=true", KI_MAX_SERVICES - 1 - i);
        assert(!parse(text, &units[i]));
    }
    assert(!ki_order(units, KI_MAX_SERVICES, 0, order, &count, &error));
    assert(count == KI_MAX_SERVICES);
    for (int i = 0; i < count; i++) assert(order[i] == count - 1 - i);
    assert(ki_order(units, KI_MAX_SERVICES + 1, 0, order, &count, &error) == -1);
    assert(error.code == KI_E_BOUND && count == 0);
    printf("config: %d parser cases plus dependency closure, ordering, missing, cycle and capacity checks passed\n", cases);
    return 0;
}
