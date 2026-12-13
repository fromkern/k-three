/* SPDX-License-Identifier: EUPL-1.2 */
#include "ksh.h"
static struct ksh_environment environment;
static struct ksh_plan plan;
static struct ksh_error error;
int main(void)
{
    const char *script = "echo '$VALUE' \"$VALUE\" | cat > out";
    int length = 0;
    while (script[length]) length++;
    if (ksh_env_init(&environment)) return -1;
    if (ksh_env_set(&environment, "VALUE", "native")) return -2;
    if (ksh_parse(script, length, &environment, &plan, &error)) return -3;
    if (plan.count != 2 || plan.commands[0].argc != 3 || !plan.commands[0].pipe_next) return -4;
    if (plan.commands[0].args[1][0] != '$' || plan.commands[0].args[2][0] != 'n') return -5;
    if (plan.commands[1].output[0] != 'o') return -6;
    if (ksh_env_unset(&environment, "VALUE") || ksh_env_get(&environment, "VALUE")) return -7;
    if (!ksh_parse("echo |", 6, &environment, &plan, &error)) return -8;
    return 42;
}
