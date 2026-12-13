/* SPDX-License-Identifier: EUPL-1.2 */
#define _POSIX_C_SOURCE 200809L
#include "exec_vectors.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
int main(void)
{
    char directory[] = "build/tmp/ksh-exec-XXXXXX";
    char path[256], command[512], data[32];
    FILE *file;
    assert(exec_vectors() == 0);
    assert(mkdtemp(directory));
    snprintf(path, sizeof(path), "%s/output", directory);
    snprintf(command, sizeof(command), "/bin/echo native | /bin/cat > %s", path);
    assert(!ev_parse(command));
    assert(!ksh_host_exec_ops(&ev_ops));
    assert(!ksh_execute_pipeline(&ev_plan, 0, 1, &ev_env, &ev_ops, &ev_result));
    assert(ev_result.status == 0 && ev_result.reaped == 2);
    file = fopen(path, "r"); assert(file);
    assert(fgets(data, sizeof(data), file) && !strcmp(data, "native\n"));
    assert(!fclose(file));
    assert(!ev_parse("/not-a-trinitas-program"));
    assert(!ksh_execute_pipeline(&ev_plan, 0, 0, &ev_env, &ev_ops, &ev_result));
    assert(ev_result.status == 127 && ev_result.reaped == 1);
    assert(!unlink(path) && !rmdir(directory));
    puts("host shell executor: descriptor/child ownership, fault vectors and real pipeline passed");
    return 0;
}
