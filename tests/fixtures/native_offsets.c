/* SPDX-License-Identifier: EUPL-1.2 */
#include <stddef.h>
#include <linux/compiler_types.h>
#include <linux/kbuild.h>

int main(void)
{
    COMMENT("Native T27 word offsets from upstream compiler structures");
    DEFINE(K3_FTRACE_WORDS, sizeof(struct ftrace_branch_data));
    DEFINE(K3_LIKELY_WORDS, sizeof(struct ftrace_likely_data));
    OFFSET(K3_FTRACE_FUNC, ftrace_branch_data, func);
    OFFSET(K3_FTRACE_FILE, ftrace_branch_data, file);
    OFFSET(K3_FTRACE_LINE, ftrace_branch_data, line);
    OFFSET(K3_FTRACE_CORRECT, ftrace_branch_data, correct);
    OFFSET(K3_FTRACE_HIT, ftrace_branch_data, hit);
    OFFSET(K3_LIKELY_CONSTANT, ftrace_likely_data, constant);
    BLANK();
    DEFINE(K3_POINTER_WORDS, sizeof(void *));
    DEFINE(K3_WORD_MAX, 3812798742493L);
    return 0;
}
