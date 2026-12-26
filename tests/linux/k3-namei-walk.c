// SPDX-License-Identifier: GPL-2.0
#define __DISABLE_EXPORTS
#include <linux/sched.h>
#include <linux/namei.h>
#include <linux/stringhash.h>
#include <asm/k3_open.h>

/* real nameidata and pathname helpers */

static struct nameidata nd;
static const char extended[] = { 302, 11822, '.', 0 };
static const unsigned int expected[] = { /* native hash oracle */ };

static int component(const char *name, unsigned int length, unsigned int index,
		     unsigned long kind)
{
	unsigned long last;
	const char *end = hash_name(&nd, name, &last);

	if (end != name + length || nd.last.len != length || last != kind)
		return 1;
	if (nd.last.hash != expected[index] ||
	    full_name_hash(nd.path.dentry, name, length) != expected[index])
		return 2;
	if (!*end) {
		struct k3_hashlen pair = hashlen_string(nd.path.dentry, name);

		if (hashlen_hash(pair) != expected[index] || hashlen_len(pair) != length)
			return 3;
	}
	return 0;
}

int main(void)
{
	unsigned int flags;

	nd.path.dentry = (struct dentry *)3812798742494UL;
	if (component(".", 1, 0, LAST_DOT) || component("..", 2, 1, LAST_DOTDOT))
		return 1;
	if (component(".../x", 3, 2, LAST_NORM) || component("a../", 3, 3, LAST_NORM))
		return 2;
	if (component("..hidden", 8, 4, LAST_NORM) || component(extended, 3, 5, LAST_NORM))
		return 3;
	if (component("./", 1, 0, LAST_DOT) || component("../", 2, 1, LAST_DOTDOT))
		return 4;
	for (unsigned int raw = 0; raw < 8; raw++) {
		if (!k3_rename_flags(raw, &flags) ||
		    !!(flags & RENAME_NOREPLACE) != raw % 2 ||
		    !!(flags & RENAME_EXCHANGE) != raw / 2 % 2 ||
		    !!(flags & RENAME_WHITEOUT) != raw / 4)
			return 5;
	}
	if (k3_rename_flags(8, &flags) || k3_rename_flags(65537, &flags))
		return 6;
	if (k3_namei_mode(0177777, S_IALLUGO, S_IFREG) != 0107777 ||
	    k3_namei_mode(06752, S_IRWXUGO + S_ISVTX, S_IFDIR) != 040752 ||
	    k3_namei_mode(07755, 01640, 0) != 01640)
		return 7;
	return 42;
}
