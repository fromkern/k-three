/* SPDX-License-Identifier: EUPL-1.2 */
/* Host Linux reference utility; native kernel bindings are not yet available. */
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/utsname.h>
#include <unistd.h>
static int proc_value(const char *path, const char *label)
{
    FILE *file = fopen(path, "r");
    char text[256];
    size_t length;
    if (!file) { fprintf(stderr, "kfetch: %s: %s\n", path, strerror(errno)); return 1; }
    if (!fgets(text, sizeof(text), file)) { fclose(file); fprintf(stderr, "kfetch: cannot read %s\n", path); return 1; }
    length = strlen(text);
    if (length && text[length - 1] == '\n') text[length - 1] = 0;
    if (fclose(file)) return 1;
    return printf("%s: %s\n", label, text) < 0;
}
int main(int argc, char **argv)
{
    struct utsname name;
    long page_size, pages;
    int status = 0;
    (void)argv;
    if (argc != 1) { fputs("usage: kfetch\n", stderr); return 2; }
    if (uname(&name)) { perror("kfetch: uname"); return 1; }
    if (printf("Trinitas kfetch (host reference)\nKernel: %s %s\nHost: %s\nMachine: %s\n",
               name.sysname, name.release, name.nodename, name.machine) < 0) return 1;
    if (proc_value("/proc/uptime", "Uptime / idle seconds")) status = 1;
    if (proc_value("/proc/loadavg", "Load / processes")) status = 1;
    page_size = sysconf(_SC_PAGESIZE);
    pages = sysconf(_SC_PHYS_PAGES);
    if (page_size < 0 || pages < 0) {
        fputs("kfetch: physical memory queries unavailable\n", stderr); status = 1;
    } else if (printf("Host memory: %ld pages, %ld octets per page\n", pages, page_size) < 0) status = 1;
    if (fflush(stdout) == EOF) status = 1;
    return status;
}
