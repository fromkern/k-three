/* SPDX-License-Identifier: EUPL-1.2 */
/* Initcall order from Linux's INIT_CALLS. Index zero means ordinary data. */
static const char *const k3_initcall_names[] = {
    NULL, ".initcallearly.init", ".initcall0.init",
    ".initcall1.init", ".initcall1s.init", ".initcall2.init", ".initcall2s.init",
    ".initcall3.init", ".initcall3s.init", ".initcall4.init", ".initcall4s.init",
    ".initcall5.init", ".initcall5s.init", ".initcallrootfs.init",
    ".initcall6.init", ".initcall6s.init", ".initcall7.init", ".initcall7s.init",
    ".con_initcall.init"
};
#define K3_INITCALL_COUNT ((int)(sizeof(k3_initcall_names)/sizeof(k3_initcall_names[0]))-1)
static int k3_initcall_index(const char *name)
{
    for(int i=1;i<=K3_INITCALL_COUNT;i++)
        if(!strcmp(name,k3_initcall_names[i])) return i;
    return 0;
}
