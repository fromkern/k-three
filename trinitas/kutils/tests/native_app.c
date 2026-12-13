/* SPDX-License-Identifier: EUPL-1.2 */
#include "kutils_app.h"
static struct ku_workspace workspace;
static struct ku_platform platform;
static char output[81];
static int written;
static int position;
static char *arguments[5];
static char *environment[2];
static long input(void *context, long descriptor, char *text, long count)
{
    const char *source = context;
    if (descriptor || !count) return -TR_EIO;
    if (!source[position]) return 0;
    *text = source[position++];
    return 1;
}
static long write_output(void *context, long descriptor, const char *text, long count)
{
    if (!context || descriptor != 1 || !count || written >= 80) return -TR_EIO;
    output[written++] = text[0]; output[written] = 0;
    return 1;
}
int main(void)
{
    platform.io.context = "one\ntwo\n";
    platform.io.read = input;
    platform.io.write = write_output;
    platform.open_input = 0; platform.close_input = 0; platform.file_context = 0;
    environment[0] = "T27=native"; environment[1] = 0;
    arguments[0] = "kutils"; arguments[1] = "echo";
    arguments[2] = "native"; arguments[3] = 0;
    if (ku_app(3, arguments, environment, &platform, &workspace)) return -1;
    if (tr_strcmp(output, "native\n")) return -2;
    written = 0;
    arguments[0] = "env"; arguments[1] = 0;
    if (ku_app(1, arguments, environment, &platform, &workspace)) return -3;
    if (tr_strcmp(output, "T27=native\n")) return -4;
    written = 0;
    arguments[0] = "head"; arguments[1] = "-n"; arguments[2] = "1"; arguments[3] = 0;
    if (ku_app(3, arguments, environment, &platform, &workspace)) return -5;
    if (tr_strcmp(output, "one\n")) return -6;
    arguments[0] = "false"; arguments[1] = 0;
    if (ku_app(1, arguments, environment, &platform, &workspace) != 1) return -7;
    arguments[0] = "true";
    if (ku_app(1, arguments, environment, &platform, &workspace)) return -8;
    return 42;
}
