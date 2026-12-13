/* SPDX-License-Identifier: EUPL-1.2 */
#include "engine.h"
#include <stdio.h>
#include <string.h>
/* Offline host validator. Deliberately no PID 1 claim or mutation mode. */
static struct ki_service services[KI_MAX_SERVICES];
static struct ki_engine engine;
static char text[KI_CONFIG_CAP + 1];
int main(int argc, char **argv)
{
    int i, count = argc - 2;
    struct ki_config_error error;
    if (argc < 3 || count > KI_MAX_SERVICES) {
        fprintf(stderr, "usage: %s TARGET SERVICE-FILE...\nOffline host configuration validator; native PID 1 unavailable.\n", argv[0]);
        return 2;
    }
    for (i = 0; i < count; i++) {
        FILE *file = fopen(argv[i + 2], "r");
        size_t size;
        if (!file) { perror(argv[i + 2]); return 1; }
        size = fread(text, 1, sizeof(text), file);
        if (ferror(file)) { fclose(file); perror("read service"); return 1; }
        fclose(file);
        if (size > KI_CONFIG_CAP) { fprintf(stderr, "%s: config too large\n", argv[i + 2]); return 1; }
        if (ki_parse_service(text, (int)size, &services[i], &error) < 0) {
            fprintf(stderr, "%s:%d: %s\n", argv[i + 2], error.line, error.message);
            return 1;
        }
    }
    if (ki_engine_init(&engine, services, count, argv[1], &error) < 0) {
        fprintf(stderr, "transaction rejected: %s\n", error.message);
        return 1;
    }
    puts("Validated startup plan (no operations executed):");
    for (i = 0; i < engine.selected; i++) puts(services[engine.order[i]].name);
    return 0;
}
