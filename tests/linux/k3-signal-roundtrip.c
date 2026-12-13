/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/errno.h>
#include <asm/k3_signal_entry.h>
#include <asm/k3_sigset.h>
#include <k3/uaccess.h>

/* Isolated VM, with supervisor ASID 0, user ASID 1 and a private trap
 * stack. User code executes at the last virtual page. SAVED_PC must
 * retain its high address when transported through struct sigcontext.
 */
#define USER_TEXT (-729)
#define USER_SP 59760
#define NEW_SP 59700
#define SIGNAL_FRAME ((struct sigcontext *)59768)
#define PARTIAL_FRAME ((struct sigcontext *)60500)

int k3_signal_test_setup(int start, int user, int resume);
int k3_signal_test_handle(struct k3_exception_frame *frame);

int k3_signal_test_setup(int start, int user, int resume)
{
    int phys, va, pa;
    if (!k3t_translate(0, start, 4, &phys)) return -10;
    if (k3t_write(1, 1) || !k3t_command(4)) return -11;
    if (!k3t_pfn_to_addr(k3t_addr_to_pfn(start), &va)) return -12;
    if (!k3t_pfn_to_addr(k3t_addr_to_pfn(phys), &pa)) return -13;
    /* The supervisor transition and control page are not user accessible. */
    if (!k3t_map(1, va, pa, 5) || !k3t_map(1, 531441, 531441, 3)) return -14;
    if (!k3t_map(1, 59049, 4782969, 11) || !k3t_map(1, 59778, 4783698, 11)) return -15;
    if (!k3t_map(0, 4784427, 4784427, 3) || k3t_write(26, 4785156)) return -16;
    if (!k3t_map(0, USER_TEXT, 4785156, 3)) return -17;
    if (!k3t_memmove(USER_TEXT, user, resume - user + 1)) return -18;
    if (!k3t_map(1, USER_TEXT, 4785156, 13) || !k3t_unmap(0, USER_TEXT)) return -19;
    if (k3t_write(18, USER_TEXT) || k3t_write(19, USER_SP)) return -20;
    return k3t_write(1, 1);
}

int k3_signal_test_handle(struct k3_exception_frame *frame)
{
    sigset_t mask, out;
    struct sigcontext context;
    int pc = k3t_read(11);

    if (k3t_read(13) != 1 || k3t_read(12) != 1 || k3t_read(27) != USER_SP) return -21;
    if (k3t_read(9) != 19) return -35;
    if (pc != USER_TEXT + 3) return -36;
    sigfillset(&mask);
    sigemptyset(&out);
    /* A partial frame crosses into an unmapped page. The valid frame
     * spans the two user pages, starting ten cells before the boundary.
     */
    if (k3_save_user_sigcontext(PARTIAL_FRAME, frame, &mask) != -EFAULT) return -22;
    if (k3_restore_user_sigcontext(frame, &out, PARTIAL_FRAME) != -EFAULT) return -23;
    if (k3_save_user_sigcontext(SIGNAL_FRAME, frame, &mask)) return -24;
    if (k3t_copy_from_user((int)&context, 1, (int)SIGNAL_FRAME, sizeof(context))) return -25;
    if (context.regs[0] != 41 || context.regs[1] != 16 || context.regs[7] != USER_SP ||
        context.mode != 1 || context.epc != (unsigned long)pc) return -26;

    context.regs[0]++;
    context.regs[7] = NEW_SP;
    context.epc = pc + 1; /* skip the failure trap */
    context.mode = 0;
    if (k3t_copy_to_user(1, (int)SIGNAL_FRAME, (int)&context, sizeof(context))) return -27;
    if (k3_restore_user_sigcontext(frame, &out, SIGNAL_FRAME) != -EINVAL ||
        frame->regs.r0 != 41 || k3t_read(11) != pc || k3t_read(27) != USER_SP ||
        !sigisemptyset(&out)) return -28;

    context.mode = 1;
    if (k3t_copy_to_user(1, (int)SIGNAL_FRAME, (int)&context, sizeof(context))) return -29;
    if (k3_restore_user_sigcontext(frame, &out, SIGNAL_FRAME)) return -30;
    if (k3t_read(11) != pc + 1 || k3t_read(27) != NEW_SP || frame->regs.r0 != 42) return -31;
    sigdelset(&mask, SIGKILL);
    sigdelset(&mask, SIGSTOP);
    return sigequalsets(&mask, &out) ? 0 : -32;
}
