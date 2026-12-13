/* SPDX-License-Identifier: EUPL-1.2 */
#include "config.h"
struct ki_service native_units[2];
struct ki_config_error native_error;
int native_order[2];
int native_count;
int native_length(const char *s)
{
    int i = 0;
    while (s[i]) i++;
    return i;
}
int main(void)
{
    const char *target = "[Target]\nName=basic.target\nRequires=console\n";
    const char *service = "[Service]\nName=console\nExec=/bin/kbox sh\nRestartDelay=3812798742493\n";
    if (ki_parse_service(target, native_length(target), &native_units[0], &native_error)) return -1;
    if (ki_parse_service(service, native_length(service), &native_units[1], &native_error)) return -2;
    if (native_units[1].restart_delay != KI_T27_MAX || native_units[1].argc != 2) return -3;
    if (ki_order(native_units, 2, "basic.target", native_order, &native_count, &native_error)) return -4;
    if (native_count != 2 || native_order[0] != 1 || native_order[1] != 0) return -5;
    ki_shutdown_order(native_order, native_count);
    if (native_order[0] != 0) return -6;
    return 42;
}
