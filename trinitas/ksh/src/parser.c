/* SPDX-License-Identifier: EUPL-1.2 */
#include "ksh.h"
static int same(const char *a, const char *b)
{
    int i = 0;
    while (a[i] && a[i] == b[i]) i++;
    return a[i] == b[i];
}
static int copy(char *out, const char *in, int capacity)
{
    int i = 0;
    while (in[i]) {
        if (i >= capacity - 1) return -1;
        out[i] = in[i];
        i++;
    }
    out[i] = 0;
    return 0;
}
static int keychar(char c, int first)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' ||
        (!first && c >= '0' && c <= '9');
}
static int validkey(const char *key)
{
    int i;
    if (!key || !key[0]) return 0;
    for (i = 0; key[i]; i++) if (i >= KSH_KEY - 1 || !keychar(key[i], i == 0)) return 0;
    return 1;
}
int ksh_env_init(struct ksh_environment *env)
{
    if (!env) return -1;
    env->count = 0;
    env->status = 0;
    return 0;
}
const char *ksh_env_get(const struct ksh_environment *env, const char *key)
{
    int i;
    if (!env || !key) return 0;
    for (i = 0; i < env->count; i++) if (same(env->variables[i].key, key)) return env->variables[i].value;
    return 0;
}
int ksh_env_set(struct ksh_environment *env, const char *key, const char *value)
{
    int i, n = 0;
    if (!env || !validkey(key) || !value) return -1;
    while (value[n]) if (++n >= KSH_VALUE) return -1;
    for (i = 0; i < env->count; i++) if (same(env->variables[i].key, key)) break;
    if (i >= KSH_ENV) return -1;
    copy(env->variables[i].key, key, KSH_KEY);
    copy(env->variables[i].value, value, KSH_VALUE);
    if (i == env->count) env->count++;
    return 0;
}
int ksh_env_unset(struct ksh_environment *env, const char *key)
{
    int i;
    if (!env || !validkey(key)) return -1;
    for (i = 0; i < env->count; i++) if (same(env->variables[i].key, key)) {
        env->count--;
        if (i != env->count) {
            copy(env->variables[i].key, env->variables[env->count].key, KSH_KEY);
            copy(env->variables[i].value, env->variables[env->count].value, KSH_VALUE);
        }
        break;
    }
    return 0;
}
static int fail(struct ksh_error *error, int position, const char *message)
{
    if (error) { error->position = position; copy(error->message, message, 96); }
    return -1;
}
static int add(char *word, int *used, char c)
{
    if (*used >= KSH_WORD - 1) return -1;
    word[*used] = c;
    *used = *used + 1;
    return 0;
}
static int expand(const char *text, int length, int *at,
                   const struct ksh_environment *env, char *word, int *used)
{
    char key[KSH_KEY];
    char digits[27];
    const char *value;
    int n = 0, braces = 0, i;
    long status;
    (*at)++;
    if (*at >= length) return add(word, used, '$');
    if (text[*at] == '?') {
        (*at)++;
        status = env->status;
        if (status < 0 || status > 3812798742493L) return -1;
        do { digits[n++] = (char)('0' + status % 10); status /= 10; } while (status);
        while (n) if (add(word, used, digits[--n])) return -1;
        return 0;
    }
    if (text[*at] == '{') { braces = 1; (*at)++; }
    while (*at < length && keychar(text[*at], n == 0)) {
        if (n >= KSH_KEY - 1) return -1;
        key[n++] = text[(*at)++];
    }
    if (!n) {
        if (braces) return -1;
        return add(word, used, '$');
    }
    key[n] = 0;
    if (braces) {
        if (*at >= length || text[*at] != '}') return -1;
        (*at)++;
    }
    value = ksh_env_get(env, key);
    if (!value) return 0;
    for (i = 0; value[i]; i++) if (add(word, used, value[i])) return -1;
    return 0;
}
static int token(const char *text, int length, int *at,
                  const struct ksh_environment *env, char *word)
{
    int used = 0, quote = 0;
    while (*at < length) {
        char c = text[*at];
        if (!quote && (c == ' ' || c == '\t' || c == '\n' || c == ';' || c == '|' || c == '<' || c == '>')) break;
        (*at)++;
        if (!c || (c < ' ' && c != '\t' && c != '\n')) return -1;
        if (c == '\\' && quote != '\'') {
            if (*at >= length) return -1;
            c = text[(*at)++];
            if (!c) return -1;
            if (c == '\n') continue;
            if (quote == '"' && c != '$' && c != '"' && c != '\\') {
                if (add(word, &used, '\\')) return -1;
            }
            if (add(word, &used, c)) return -1;
        } else if (c == '\'' || c == '"') {
            if (quote == c) quote = 0;
            else if (!quote) quote = c;
            else if (add(word, &used, c)) return -1;
        } else if (c == '$' && quote != '\'') {
            (*at)--;
            if (expand(text, length, at, env, word, &used)) return -1;
        } else if ((c == '`' && quote != '\'') || (!quote && (c == '&' || c == '(' || c == ')'))) {
            return -1;
        } else if (add(word, &used, c)) return -1;
    }
    if (quote) return -1;
    word[used] = 0;
    return 0;
}
static void command_init(struct ksh_command *command)
{
    command->argc = 0;
    command->pipe_next = 0;
    command->input[0] = 0;
    command->output[0] = 0;
    command->error[0] = 0;
    command->append = 0;
}
int ksh_parse(const char *text, int length, const struct ksh_environment *env,
               struct ksh_plan *plan, struct ksh_error *error)
{
    int at = 0, current = 0, expect = 0;
    char word[KSH_WORD];
    struct ksh_command *command;
    if (!text || !env || !plan || length < 0 || length > KSH_INPUT)
        return fail(error, 0, "invalid shell input size or pointer");
    plan->count = 0;
    if (error) { error->position = 0; error->message[0] = 0; }
    command_init(&plan->commands[0]);
    while (at < length) {
        char c = text[at];
        command = &plan->commands[current];
        if (c == ' ' || c == '\t' || c == '\r') { at++; continue; }
        if (c == '#') { while (at < length && text[at] != '\n') at++; continue; }
        if (c == ';' || c == '\n' || c == '|') {
            if (!command->argc) {
                if (command->input[0] || command->output[0] || command->error[0])
                    return fail(error, at, "redirection requires command");
                if ((c == '\n' || c == ';') && !expect) { at++; continue; }
                return fail(error, at, "empty pipeline command");
            }
            if (c == '|' && at + 1 < length && text[at + 1] == '|') return fail(error, at, "conditional lists unavailable");
            command->pipe_next = c == '|';
            plan->count = current + 1;
            at++;
            expect = c == '|';
            if (current + 1 >= KSH_COMMANDS) {
                while (at < length && (text[at] == ' ' || text[at] == '\n' || text[at] == '\t')) at++;
                if (at == length && !expect) return 0;
                return fail(error, at, "command capacity exceeded");
            }
            current++;
            command_init(&plan->commands[current]);
            continue;
        }
        if (c == '<' || c == '>' || (c == '2' && at + 1 < length && text[at + 1] == '>')) {
            int kind = c == '<' ? 0 : (c == '2' ? 2 : 1);
            char *path;
            if (kind == 2) at++;
            at++;
            if (kind == 1 && at < length && text[at] == '>') { command->append = 1; at++; }
            if (at < length && (text[at] == '<' || text[at] == '>')) return fail(error, at, "unsupported redirection");
            while (at < length && (text[at] == ' ' || text[at] == '\t')) at++;
            if (at >= length || text[at] == ';' || text[at] == '|' || text[at] == '\n' || text[at] == '#') return fail(error, at, "missing redirection path");
            if (token(text, length, &at, env, word) || !word[0]) return fail(error, at, "invalid redirection path");
            path = kind == 0 ? command->input : (kind == 1 ? command->output : command->error);
            if (path[0]) return fail(error, at, "duplicate redirection");
            copy(path, word, KSH_WORD);
            continue;
        }
        if (command->argc >= KSH_ARGS) return fail(error, at, "argument capacity exceeded");
        if (token(text, length, &at, env, command->args[command->argc])) return fail(error, at, "invalid quoting, expansion or word capacity");
        command->argc++;
        expect = 0;
    }
    if (expect) return fail(error, at, "missing pipeline command");
    if (plan->commands[current].argc) plan->count = current + 1;
    else if (plan->commands[current].input[0] || plan->commands[current].output[0] || plan->commands[current].error[0])
        return fail(error, at, "redirection requires command");
    return 0;
}
