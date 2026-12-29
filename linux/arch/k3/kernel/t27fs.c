// SPDX-License-Identifier: EUPL-1.2
/* T27FS v1. Single-device, synchronous Linux filesystem for native cells.
 * Keep the catalog in RAM, transfer file contents directly through DMA.
 * One controller transaction publishes data, allocation and names together. */
#include <linux/init.h>
#include <linux/fs.h>
#include <linux/fs_context.h>
#include <linux/init_syscalls.h>
#include <linux/ramfs.h>
#include <linux/statfs.h>
#include <linux/uaccess.h>
#include <asm/io.h>
#include <asm/k3_open.h>
#include <asm/k3_statx.h>

#define CELLS 64
#define SECTORS 256
#define NODES 27
#define MAP_START (NODES + 1)
#define DATA_START (MAP_START + SECTORS / CELLS)
#define MAX_CELLS ((SECTORS - DATA_START) * CELLS)
#define REG(n) ((volatile void *)(6019UL + (n)))
#define READ_SECTOR 1
#define WRITE_SECTOR 2
#define COMMIT 3
#define BEGIN 4
#define ABORT 5

/* Sector i (1..27) is slot i. Parent zero is the root. Negative parents
 * exist only in memory while an unlinked file still has open references. */
struct t27_record {
    long parent, mode, cells, first;
    char name[60];
};
_Static_assert(sizeof(struct t27_record) == CELLS, "one catalog sector");
static struct t27_record records[NODES + 1];
static unsigned int opens[NODES + 1];
/* Zero terminates a chain. Free cells in the map contain -1. */
static long links[SECTORS], pending[SECTORS];
static DEFINE_MUTEX(t27_lock);
static const struct inode_operations dir_ops, regular_ops;
static const struct file_operations data_ops;

static int command(int op, int block, void *buffer)
{
    unsigned long flags;
    long status;
    local_irq_save(flags);
    if (buffer) {
        k3_iowrite_word(block, REG(1));
        k3_iowrite_word((long)buffer, REG(2));
        k3_iowrite_word(CELLS, REG(3));
    }
    k3_iowrite_word(op, REG(4));
    status = k3_ioread_word(REG(5));
    local_irq_restore(flags);
    return status ? -EIO : 0;
}

static int begin_update(void)
{
    memcpy(pending, links, sizeof(links));
    return command(BEGIN, 0, NULL);
}

static int finish_update(int err)
{
    int i;
    for (i = 0; !err && i < SECTORS; i += CELLS)
        if (memcmp(links + i, pending + i, CELLS))
            err = command(WRITE_SECTOR, MAP_START + i / CELLS, pending + i);
    if (!err)
        err = command(COMMIT, 0, NULL);
    if (err)
        command(ABORT, 0, NULL);
    else
        memcpy(links, pending, sizeof(links));
    return err;
}

static void free_chain(long *map, long head)
{
    while (head) {
        long next = map[head];
        map[head] = -1;
        head = next;
    }
}

static long allocate_block(void)
{
    int i;
    for (i = DATA_START; i < SECTORS; i++) {
        if (pending[i] < 0) {
            pending[i] = 0;
            return i;
        }
    }
    return -ENOSPC;
}

static struct t27_record *entry(struct inode *inode)
{
    return inode->i_private;
}

static void resize_inode(struct inode *inode, long cells)
{
    loff_t size = { 0 };
    size.low = cells;
    i_size_write(inode, size);
    inode_set_mtime_to_ts(inode, inode_set_ctime_current(inode));
}

static ssize_t t27_read(struct file *file, char __user *dst, size_t count, loff_t *pos)
{
    struct t27_record *node = entry(file_inode(file));
    long data[CELLS], block, offset, skip, done = 0;
    int err = 0;

    if (!pos || pos->high || pos->low < 0)
        return -EINVAL;
    mutex_lock(&t27_lock);
    if (pos->low >= node->cells)
        goto out;
    count = min_t(size_t, count, node->cells - pos->low);
    block = node->first;
    skip = pos->low / CELLS;
    while (skip-- > 0)
        block = links[block];
    offset = pos->low % CELLS;
    while (done < count) {
        size_t n = min_t(size_t, CELLS - offset, count - done);
        err = command(READ_SECTOR, block, data);
        if (err)
            break;
        if (copy_to_user(dst + done, data + offset, n)) {
            err = -EFAULT;
            break;
        }
        done += n;
        offset = 0;
        block = links[block];
    }
    pos->low += done;
out:
    mutex_unlock(&t27_lock);
    return done ? done : err;
}

static ssize_t t27_write(struct file *file, const char __user *src, size_t count, loff_t *pos)
{
    struct inode *inode = file_inode(file);
    struct t27_record *node = entry(inode);
    struct t27_record updated;
    long data[CELLS], at, end, start, *link;
    int err = 0;
    if (!count)
        return 0;
    if (!pos || pos->high || pos->low < 0)
        return -EINVAL;
    mutex_lock(&t27_lock);
    start = k3_abi_has(file->f_flags, O_APPEND) ? node->cells : pos->low;
    if (start > MAX_CELLS || count > MAX_CELLS - start) {
        err = -ENOSPC;
        goto out;
    }
    end = start + count;
    updated = *node;
    err = begin_update();
    if (err)
        goto out;
    link = &updated.first;
    for (at = 0; at < end; at += CELLS) {
        long from = max(at, start), to = min(at + CELLS, end);
        if (!*link) {
            long allocated = allocate_block();
            if (allocated < 0) {
                err = -ENOSPC;
                break;
            }
            *link = allocated;
            memset(data, 0, sizeof(data));
        } else if (at + CELLS <= start) {
            link = &pending[*link];
            continue;
        } else {
            err = command(READ_SECTOR, *link, data);
            if (err)
                break;
        }
        if (to > from && copy_from_user(data + (from - at), src + (from - start), to - from)) {
            err = -EFAULT;
            break;
        }
        err = command(WRITE_SECTOR, *link, data);
        if (err)
            break;
        link = &pending[*link];
    }
    if (updated.cells < end)
        updated.cells = end;
    if (!err && updated.parent >= 0)
        err = command(WRITE_SECTOR, node - records, &updated);
    err = finish_update(err);
    if (!err) {
        *node = updated;
        pos->low = end;
        resize_inode(inode, updated.cells);
    }
out:
    mutex_unlock(&t27_lock);
    return err ? (ssize_t)err : (ssize_t)count;
}

static int t27_setattr(struct mnt_idmap *idmap, struct dentry *dentry, struct iattr *attr)
{
    struct inode *inode = d_inode(dentry);
    struct t27_record *node = entry(inode);
    struct t27_record updated;
    int err = setattr_prepare(idmap, dentry, attr);
    if (err)
        return err;
    if (attr->ia_valid & (ATTR_UID | ATTR_GID | ATTR_MODE))
        return -EOPNOTSUPP;
    if (attr->ia_valid & ATTR_SIZE) {
        if (attr->ia_size.high || attr->ia_size.low)
            return -EOPNOTSUPP;
        mutex_lock(&t27_lock);
        updated = *node;
        updated.first = updated.cells = 0;
        err = begin_update();
        if (!err) {
            free_chain(pending, node->first);
            if (node->parent >= 0)
                err = command(WRITE_SECTOR, node - records, &updated);
            err = finish_update(err);
        }
        if (!err) {
            *node = updated;
            resize_inode(inode, 0);
        }
        mutex_unlock(&t27_lock);
        if (err)
            return err;
    }
    setattr_copy(idmap, inode, attr);
    return 0;
}

static int t27_open(struct inode *inode, struct file *file)
{
    mutex_lock(&t27_lock);
    opens[entry(inode) - records]++;
    mutex_unlock(&t27_lock);
    return 0;
}

static int t27_release(struct inode *inode, struct file *file)
{
    struct t27_record *node = entry(inode);
    mutex_lock(&t27_lock);
    if (!--opens[node - records] && node->parent < 0) {
        free_chain(links, node->first);
        memset(node, 0, sizeof(*node));
    }
    mutex_unlock(&t27_lock);
    return 0;
}

static int t27_sync(struct file *file, loff_t start, loff_t end, int datasync)
{
    int err;
    mutex_lock(&t27_lock);
    err = command(COMMIT, 0, NULL);
    mutex_unlock(&t27_lock);
    return err;
}

static const struct file_operations data_ops = {
    .open = t27_open,
    .release = t27_release,
    .read = t27_read,
    .write = t27_write,
    .llseek = default_llseek,
    .fsync = t27_sync,
};
static const struct inode_operations regular_ops = {
    .getattr = simple_getattr,
    .setattr = t27_setattr,
};

static struct inode *new_node(struct super_block *sb, struct inode *dir,
                              int slot, umode_t mode)
{
    struct inode *inode = ramfs_get_inode(sb, dir, mode, 0);
    if (inode) {
        inode->i_private = &records[slot];
        inode->i_ino = slot + 1;
        if (S_ISDIR(mode)) {
            inode->i_op = &dir_ops;
        } else {
            inode->i_op = &regular_ops;
            inode->i_fop = &data_ops;
            resize_inode(inode, records[slot].cells);
        }
    }
    return inode;
}

static int add_node(struct inode *dir, struct dentry *dentry, umode_t mode)
{
    struct t27_record record = { 0 };
    struct inode *inode;
    int slot, err;
    if (dentry->d_name.len >= sizeof(record.name))
        return -ENAMETOOLONG;
    mutex_lock(&t27_lock);
    for (slot = 1; slot <= NODES && records[slot].mode; slot++);
    if (slot > NODES) {
        err = -ENOSPC;
        goto out;
    }
    inode = new_node(dir->i_sb, dir, slot, mode);
    if (!inode) {
        err = -ENOMEM;
        goto out;
    }
    record.mode = mode;
    record.parent = entry(dir) - records;
    memcpy(record.name, dentry->d_name.name, dentry->d_name.len);
    err = begin_update();
    if (!err)
        err = finish_update(command(WRITE_SECTOR, slot, &record));
    if (err) {
        iput(inode);
        goto out;
    }
    records[slot] = record;
    d_instantiate(dentry, inode);
    dget(dentry);
    if (S_ISDIR(mode))
        inc_nlink(dir);
    inode_set_mtime_to_ts(dir, inode_set_ctime_current(dir));
out:
    mutex_unlock(&t27_lock);
    return err;
}

static int t27_create(struct mnt_idmap *idmap, struct inode *dir,
                      struct dentry *dentry, umode_t mode, bool excl)
{
    return add_node(dir, dentry, S_IFREG + mode % 4096);
}

static struct dentry *t27_mkdir(struct mnt_idmap *idmap, struct inode *dir,
                                struct dentry *dentry, umode_t mode)
{
    return ERR_PTR(add_node(dir, dentry, S_IFDIR + mode % 4096));
}

/* Clear the name immediately. An unlinked open inode retains its chain
 * until the last release. Unreachable chains are reclaimed on mount. */
static int discard(struct t27_record *node)
{
    struct t27_record empty = { 0 };
    int slot = node - records;
    if (!opens[slot])
        free_chain(pending, node->first);
    return command(WRITE_SECTOR, slot, &empty);
}

static void detached(struct t27_record *node)
{
    if (opens[node - records])
        node->parent = -1;
    else
        memset(node, 0, sizeof(*node));
}

static int t27_remove(struct inode *dir, struct dentry *dentry)
{
    struct t27_record *node = entry(d_inode(dentry));
    int err;
    bool directory = d_is_dir(dentry);
    if (directory && !simple_empty(dentry))
        return -ENOTEMPTY;
    mutex_lock(&t27_lock);
    err = begin_update();
    if (!err)
        err = finish_update(discard(node));
    if (!err) {
        detached(node);
        err = directory ? simple_rmdir(dir, dentry) : simple_unlink(dir, dentry);
    }
    mutex_unlock(&t27_lock);
    return err;
}

static int t27_rename(struct mnt_idmap *idmap, struct inode *old_dir,
                      struct dentry *old, struct inode *dir,
                      struct dentry *dest, unsigned int flags)
{
    struct t27_record *node = entry(d_inode(old)), *victim = NULL, moved;
    int err;
    if (flags && flags != RENAME_NOREPLACE)
        return -EOPNOTSUPP;
    if (dest->d_name.len >= sizeof(moved.name))
        return -ENAMETOOLONG;
    if (d_really_is_positive(dest)) {
        if (flags)
            return -EEXIST;
        if (!simple_empty(dest))
            return -ENOTEMPTY;
        victim = entry(d_inode(dest));
    }
    mutex_lock(&t27_lock);
    moved = *node;
    moved.parent = entry(dir) - records;
    memset(moved.name, 0, sizeof(moved.name));
    memcpy(moved.name, dest->d_name.name, dest->d_name.len);
    err = begin_update();
    if (!err) {
        if (victim)
            err = discard(victim);
        if (!err)
            err = command(WRITE_SECTOR, node - records, &moved);
        err = finish_update(err);
    }
    if (!err) {
        *node = moved;
        if (victim)
            detached(victim);
        err = simple_rename(idmap, old_dir, old, dir, dest, 0);
    }
    mutex_unlock(&t27_lock);
    return err;
}

static const struct inode_operations dir_ops = {
    .create = t27_create,
    .mkdir = t27_mkdir,
    .lookup = simple_lookup,
    .unlink = t27_remove,
    .rmdir = t27_remove,
    .rename = t27_rename,
    .getattr = simple_getattr,
};

static int read_volume(void)
{
    long header[CELLS], buf[CELLS];
    int i, j, err;
    if (!k3_ioread_word(REG(0)) || k3_ioread_word(REG(6)) != SECTORS)
        return -EINVAL;
    memset(records, 0, sizeof(records));
    memset(opens, 0, sizeof(opens));
    memset(links, 0, sizeof(links));
    if (command(READ_SECTOR, 0, header))
        return -EIO;
    if (!header[0]) {
        /* Never format media merely because its signature was damaged. */
        for (i = 0; i < SECTORS; i++) {
            if (command(READ_SECTOR, i, buf))
                return -EIO;
            for (j = 0; j < CELLS; j++)
                if (buf[j])
                    return -EINVAL;
        }
        header[0] = 'T'; header[1] = '2'; header[2] = '7';
        header[3] = 'F'; header[4] = 'S'; header[5] = 1;
        header[6] = SECTORS; header[7] = CELLS; header[8] = NODES;
        err = begin_update();
        if (err)
            return err;
        for (i = DATA_START; i < SECTORS; i++)
            pending[i] = -1;
        return finish_update(command(WRITE_SECTOR, 0, header));
    }
    if (header[0] != 'T' || header[1] != '2' || header[2] != '7' ||
        header[3] != 'F' || header[4] != 'S' || header[5] != 1 ||
        header[6] != SECTORS || header[7] != CELLS || header[8] != NODES)
        return -EINVAL;
    for (i = 0; i < SECTORS; i += CELLS)
        if (command(READ_SECTOR, MAP_START + i / CELLS, links + i))
            return -EIO;
    memset(pending, 0, sizeof(pending));
    for (i = 1; i <= NODES; i++) {
        struct t27_record *node = &records[i];
        long block, left;
        if (command(READ_SECTOR, i, node))
            return -EIO;
        if (!node->mode) {
            if (node->parent || node->cells || node->first || node->name[0])
                return -EINVAL;
            continue;
        }
        if (node->parent < 0 || node->parent > NODES || node->mode < 0 ||
            node->mode > 65535 || (!S_ISDIR(node->mode) && !S_ISREG(node->mode)) ||
            node->cells < 0 || node->cells > MAX_CELLS ||
            (S_ISDIR(node->mode) && node->cells))
            return -EINVAL;
        if (!node->name[0] || strnlen(node->name, sizeof(node->name)) >= sizeof(node->name) ||
            !strcmp(node->name, ".") || !strcmp(node->name, "..") || strchr(node->name, '/'))
            return -EINVAL;
        for (j = 1; j < i; j++)
            if (records[j].mode && records[j].parent == node->parent &&
                !strcmp(records[j].name, node->name))
                return -EINVAL;
        block = node->first;
        for (left = node->cells; left > 0; left -= CELLS) {
            if (block < DATA_START || block >= SECTORS || pending[block])
                return -EINVAL;
            pending[block] = 1;
            block = links[block];
        }
        if (block)
            return -EINVAL;
    }
    for (i = DATA_START; i < SECTORS; i++)
        if (!pending[i])
            links[i] = -1;
    return 0;
}

/* Only the exported statfs fields use the Linux u64 interchange format. */
static int t27_statfs(struct dentry *dentry, struct kstatfs *stat)
{
    int i;
    __k3_u54 blocks = { SECTORS - DATA_START, 0 }, files = { NODES, 0 };
    __k3_u54 free_blocks = { 0 }, free_files = { 0 };
    mutex_lock(&t27_lock);
    for (i = DATA_START; i < SECTORS; i++)
        if (links[i] < 0)
            free_blocks.low++;
    for (i = 1; i <= NODES; i++)
        if (!records[i].mode)
            free_files.low++;
    mutex_unlock(&t27_lock);
    stat->f_type = dentry->d_sb->s_magic;
    stat->f_bsize = stat->f_frsize = CELLS;
    stat->f_namelen = sizeof(records[0].name) - 1;
    if (!k3_statx_u64(&stat->f_blocks, blocks) ||
        !k3_statx_u64(&stat->f_bfree, free_blocks) ||
        !k3_statx_u64(&stat->f_bavail, free_blocks) ||
        !k3_statx_u64(&stat->f_files, files) ||
        !k3_statx_u64(&stat->f_ffree, free_files))
        return -EOVERFLOW;
    return 0;
}

static const struct super_operations t27_super_ops = {
    .statfs = t27_statfs,
    .drop_inode = inode_just_drop,
};

static int t27_fill(struct super_block *sb, struct fs_context *fc)
{
    struct dentry *dirs[NODES + 1] = { 0 };
    struct inode *root;
    int i, added, remaining = 0;
    int err = read_volume();
    if (err)
        return err;
    sb->s_magic = 27001;
    sb->s_op = &t27_super_ops;
    sb->s_maxbytes = MAX_LFS_FILESIZE;
    sb->s_blocksize = PAGE_SIZE;
    sb->s_blocksize_bits = K3_PAGE_TRITS;
    sb->s_time_gran = 1;
    root = new_node(sb, NULL, 0, S_IFDIR + 0700);
    sb->s_root = d_make_root(root);
    if (!sb->s_root)
        return -ENOMEM;
    dirs[0] = sb->s_root;
    for (i = 1; i <= NODES; i++)
        if (records[i].mode)
            remaining++;
    /* Renames and slot reuse mean a parent can follow its child. */
    while (remaining) {
        added = 0;
        for (i = 1; i <= NODES; i++) {
            struct t27_record *node = &records[i];
            struct dentry *parent, *d;
            struct inode *inode;
            if (!node->mode || dirs[i])
                continue;
            parent = dirs[node->parent];
            if (!parent)
                continue;
            if (!d_is_dir(parent))
                return -EINVAL;
            d = d_alloc_name(parent, node->name);
            if (!d)
                return -ENOMEM;
            inode = new_node(sb, d_inode(parent), i, node->mode);
            if (!inode) {
                dput(d);
                return -ENOMEM;
            }
            d_add(d, inode);
            if (S_ISDIR(node->mode))
                inc_nlink(d_inode(parent));
            dirs[i] = d;
            remaining--;
            added++;
        }
        if (!added)
            return -EINVAL;
    }
    return 0;
}

static int t27_get_tree(struct fs_context *fc)
{
    return get_tree_single(fc, t27_fill);
}

static const struct fs_context_operations context_ops = {
    .get_tree = t27_get_tree,
};

static int t27_context(struct fs_context *fc)
{
    fc->ops = &context_ops;
    return 0;
}

static struct file_system_type t27_type = {
    .name = "t27fs",
    .init_fs_context = t27_context,
    .kill_sb = kill_litter_super,
};

static int __init t27_mount(void)
{
    int err;
    if (!k3_ioread_word(REG(0)))
        return 0;
    err = register_filesystem(&t27_type);
    if (!err)
        err = init_mkdir("/data", 0700);
    if (!err)
        err = init_mount(NULL, "/data", "t27fs", 0, NULL);
    if (!err)
        err = init_chdir("/data");
    if (err)
        panic("T27FS: cannot mount persistent disk (%d)", err);
    pr_info("T27FS: mounted /data (%d sectors of %d cells)\n", SECTORS, CELLS);
    return 0;
}
rootfs_initcall(t27_mount);
