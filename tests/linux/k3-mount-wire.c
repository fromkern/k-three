// SPDX-License-Identifier: GPL-2.0-only
#include <linux/mnt_namespace.h>
#include <linux/mount.h>
#include <linux/fs.h>
#include <linux/nsproxy.h>
#include <uapi/linux/mount.h>
#include "../../../fs/pnode.h"

/* upstream statmount and listmount wire helpers */

static struct kstatmount result;
static struct super_block super;
static struct vfsmount mountpoint;
static struct mnt_namespace space;
static struct mount leaf, master;

int main(void);

int main(void)
{
	struct mnt_id_req wire = { };
	struct mnt_id_req *req = &wire;
	struct statmount *out = &result.sm;
	mnt_query_t query;
	mnt_key_t id;
	size_t size;

	req->size.octets[0] = MNT_ID_REQ_SIZE_VER0 - 1;
	if (k3_mnt_request_size(&req->size, &size) != -EINVAL)
		return 1;
	req->size.octets[0]++;
	if (k3_mnt_request_size(&req->size, &size) || size != 24)
		return 2;
	req->mnt_id.octets[3] = 128;
	if (k3_mnt_decode(req, &query) != -EINVAL)
		return 3;
	req->mnt_id.octets[0] = 1;
	req->param.octets[0] = 65;
	req->param.octets[1] = 64;
	req->param.octets[7] = 128;
	if (k3_mnt_decode(req, &query) || query.mnt_id.low != 2147483649UL ||
	    query.mnt_id.high || k3_mnt_present(query.mnt_ns_id) ||
	    query.mask != (SM_SB_BASIC | SM_MNT_NS_ID | SM_MNT_GIDMAP) ||
	    k3_sm_options(query.mask) != 16449 || !query.param.high)
		return 4;
	req->size.octets[0] = MNT_ID_REQ_SIZE_VER1;
	if (k3_mnt_request_size(&req->size, &size) || size != 32)
		return 14;
	req->mnt_ns_fd.octets[0] = 1;
	req->mnt_ns_id.octets[0] = 29;
	if (k3_mnt_decode(req, &query) != -EINVAL)
		return 5;
	req->mnt_ns_fd.octets[0] = 0;
	for (int i = 0; i < 8; i++)
		req->mnt_id.octets[i] = 255;
	if (k3_mnt_decode(req, &query) || !k3_mnt_last(query.mnt_id) ||
	    query.mnt_ns_id.low != 29)
		return 6;
	req->param.octets[7] = 256;
	if (k3_mnt_decode(req, &query) != -EINVAL)
		return 7;
	req->size.octets[1] = 3;
	if (k3_mnt_request_size(&req->size, &size) != -E2BIG)
		return 8;
	id = k3_mnt_prev((mnt_key_t){ 0, 1 });
	if (id.high || id.low != ULONG_MAX || !k3_mnt_next(id, &id) ||
	    id.low || id.high != 1)
		return 9;

	result.seq.count = 3;
	result.mnt = &mountpoint;
	mountpoint.mnt_sb = &super;
	super.s_flags = SB_RDONLY | SB_SYNCHRONOUS | SB_DIRSYNC | SB_LAZYTIME | SB_SILENT;
	super.s_magic = 0xabcd;
	space.ns.ns_id = id;
	statmount_sb_basic(&result);
	statmount_mnt_ns_id(&result, &space);
	if (k3_sm_finalize(&result, sizeof(*out)) || out->size.octets[0] != 3 ||
	    out->size.octets[1] != 2 || out->mask.octets[0] != 65 ||
	    out->sb_magic.octets[0] != 205 || out->sb_magic.octets[1] != 171 ||
	    out->sb_flags.octets[0] != 145 || out->sb_flags.octets[1] ||
	    out->sb_flags.octets[2] || out->sb_flags.octets[3] != 2)
		return 10;
	if (!k3_fs_unpack(out->mnt_ns_id, &id) || id.low || id.high != 1)
		return 11;
	result.seq.count = 4294967295UL;
	if (k3_sm_finalize(&result, sizeof(*out)) != -EOVERFLOW)
		return 12;
	result.seq.count = 0;
	space.ns.ns_id = (mnt_key_t){ 0, ULONG_MAX };
	statmount_mnt_ns_id(&result, &space);
	if (k3_sm_finalize(&result, sizeof(*out)) != -EOVERFLOW)
		return 13;
	if (mnt_to_propagation_flags(&leaf) != 262144)
		return 15;
	leaf.mnt_t_flags = T_SHARED;
	leaf.mnt_master = &master;
	if (mnt_to_propagation_flags(&leaf) != 1572864)
		return 16;
	for (unsigned int i = 0, bit = 1; i < 15; i++, bit *= 2)
		if (k3_sm_mask(bit) != (1UL << i) || k3_sm_options(1UL << i) != bit)
			return 17;
	return 42;
}
