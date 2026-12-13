/* SPDX-License-Identifier: EUPL-1.2 */
#include "ksh.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static struct ksh_environment env;
static struct ksh_plan plan;
static struct ksh_error error;
static int parse(const char *text)
{
    return ksh_parse(text, (int)strlen(text), &env, &plan, &error);
}
static void reject(const char *text)
{
    assert(parse(text) < 0 && error.message[0]);
}
int main(void)
{
    int i;
    char longword[KSH_WORD + 8];
    char name[32];
    assert(ksh_env_init(&env) == 0);
    assert(ksh_env_set(&env, "MESSAGE", "two words") == 0);
    env.status = 17;
    assert(parse("echo '$MESSAGE' \"$MESSAGE\" ${MESSAGE} $? '' a\\ b; cat < in | cat >> out 2> errors #comment\n") == 0);
    assert(plan.count == 3);
    assert(plan.commands[0].argc == 7);
    assert(!strcmp(plan.commands[0].args[1], "$MESSAGE"));
    assert(!strcmp(plan.commands[0].args[2], "two words"));
    assert(!strcmp(plan.commands[0].args[3], "two words"));
    assert(!strcmp(plan.commands[0].args[4], "17"));
    assert(!strcmp(plan.commands[0].args[5], ""));
    assert(!strcmp(plan.commands[0].args[6], "a b"));
    assert(plan.commands[1].pipe_next && !strcmp(plan.commands[1].input, "in"));
    assert(plan.commands[2].append && !strcmp(plan.commands[2].output, "out"));
    assert(!strcmp(plan.commands[2].error, "errors"));
    assert(parse("echo pre${MISSING}post '$`literal`' \"a\\qb\"") == 0);
    assert(!strcmp(plan.commands[0].args[1], "prepost"));
    assert(!strcmp(plan.commands[0].args[2], "$`literal`"));
    assert(!strcmp(plan.commands[0].args[3], "a\\qb"));
    env.status = 3812798742493L;
    assert(parse("echo $?") == 0 && !strcmp(plan.commands[0].args[1], "3812798742493"));
    env.status = -1;
    reject("echo $?");
    env.status = 0;
    assert(parse("# only comments\n\n") == 0 && plan.count == 0);
    reject("echo 'unterminated"); reject("echo \"unterminated");
    reject("echo \\"); reject("echo ${BROKEN"); reject("echo ${}");
    reject("echo $(whoami)"); reject("echo `whoami`");
    reject("echo a && echo b"); reject("echo a || echo b");
    reject("echo a &"); reject("| echo"); reject("echo |");
    reject("> file ; true"); reject("echo > # comment");
    reject("echo >"); reject("echo <"); reject("echo >>");
    reject("echo > a > b"); reject("echo < a < b"); reject("echo 2>> a");
    reject("echo a b c d e f g h i j k l");
    reject("a;b;c;d;e;f;g;h;i");
    memset(longword, 'x', sizeof(longword)); longword[sizeof(longword)-1] = 0;
    reject(longword);
    assert(ksh_env_set(&env, "BAD-NAME", "x") < 0);
    assert(ksh_env_set(&env, "1INVALID", "x") < 0);
    assert(ksh_env_set(&env, "MESSAGE", "changed") == 0);
    assert(!strcmp(ksh_env_get(&env, "MESSAGE"), "changed"));
    assert(ksh_env_unset(&env, "MESSAGE") == 0 && !ksh_env_get(&env, "MESSAGE"));
    for (i = 0; i < KSH_ENV; i++) {
        snprintf(name, sizeof(name), "V%d", i);
        assert(ksh_env_set(&env, name, "value") == 0);
    }
    assert(ksh_env_set(&env, "EXHAUSTED", "x") < 0);
    assert(ksh_env_set(&env, "V0", "updated") == 0);
    assert(ksh_parse("", -1, &env, &plan, &error) < 0);
    assert(ksh_parse("", KSH_INPUT+1, &env, &plan, &error) < 0);
    assert(ksh_parse("x\0y", 3, &env, &plan, &error) < 0);
    assert(ksh_parse(0, 0, &env, &plan, &error) < 0);
    puts("host ksh parser: quoting, expansion, pipelines, redirections, malformed input and capacity checks passed");
    return 0;
}
