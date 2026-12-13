/* SPDX-License-Identifier: EUPL-1.2 */
#include "program_vectors.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    assert(program_vectors() == 0);
    puts("host utility entry: argc argv envp through runtime, short output, false status and absent I/O passed");
    return 0;
}
