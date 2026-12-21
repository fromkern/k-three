// SPDX-License-Identifier: GPL-2.0
#include <linux/sched.h>
#include <linux/cred.h>
#include <linux/user_namespace.h>
#include <linux/proc_ns.h>
#include <linux/fs.h>
#include <linux/posix_acl.h>
#include <asm/k3_open.h>

/* upstream idmaps and access checks */

static struct inode node;
static struct super_block sb;
static struct task_struct subject;
static struct thread_info binding;
static struct cred credentials;

int main(void)
{
	struct thread_info *saved = current_thread_info();
	int error = 0;

	subject.stack = &binding;
	subject.cred = &credentials;
	binding.task = &subject;
	k3_preempt_bind(&binding);
	node.i_sb = &sb;
	sb.s_user_ns = &init_user_ns;
	node.i_uid = KUIDT_INIT(7);
	node.i_gid = KGIDT_INIT(11);
	for (int role = 0; role < 3; role++) {
		credentials.fsuid = KUIDT_INIT(role == 0 ? 7 : 5);
		credentials.fsgid = KGIDT_INIT(role == 2 ? 9 : 11);
		for (unsigned int mode = 0; mode < 8; mode++) {
			node.i_mode = S_IFREG + (role == 0 ? 64 : role == 1 ? 8 : 1) * mode;
			for (unsigned int mask = 0; mask < 8; mask++) {
				int want = (mask % 2 ? MAY_EXEC : 0) + (mask / 2 % 2 ? MAY_WRITE : 0) +
					(mask / 4 ? MAY_READ : 0);
				int denied = (mask % 2 > mode % 2 || mask / 2 % 2 > mode / 2 % 2 ||
					      mask / 4 > mode / 4);
				int rc = acl_permission_check(&nop_mnt_idmap, &node, want | MAY_OPEN);

				if (rc != (denied ? -EACCES : 0))
					error = 1 + role;
			}
		}
	}
	k3_preempt_bind(saved);
	return error ? error : 42;
}
