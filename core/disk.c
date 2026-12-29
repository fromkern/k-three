/* SPDX-License-Identifier: EUPL-1.2 */
/* Host image transport. The device moves whole balanced words. Files,
 * allocation and namespace policy belong exclusively to the guest. */
#define _POSIX_C_SOURCE 200809L
#include "disk.h"
#include "packed.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#define CELLS (K3_DISK_MAX_SECTORS * K3_DISK_SECTOR_WORDS)
#define PAYLOAD (CELLS / 4 * 27)
#define HEADER 12
static const uint8_t magic[8] = {'K','3','D',1,27,64,0,1};
static bt_word media[CELLS], staged[CELLS];
static uint8_t image[HEADER + PAYLOAD];
static int backing = -1;
static char *path;
static bool transaction;

static uint32_t checksum(void)
{
    uint32_t crc = UINT32_MAX;
    for (size_t i = HEADER; i < sizeof(image); i++) {
        crc ^= image[i];
        for (int b = 0; b < 8; b++)
            crc = (crc >> 1) ^ ((crc & 1) ? UINT32_C(0xedb88320) : 0);
    }
    return ~crc;
}

static bool transfer(int fd, bool writing)
{
    for (size_t at = 0; at < sizeof(image);) {
        ssize_t n = writing ? write(fd, image + at, sizeof(image) - at) :
                              read(fd, image + at, sizeof(image) - at);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        at += (size_t)n;
    }
    return true;
}

static bool load_image(int fd)
{
    struct stat st;
    if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_nlink != 1 ||
        st.st_size != (off_t)sizeof(image) || !transfer(fd, false) ||
        memcmp(image, magic, sizeof(magic))) return false;
    uint32_t crc = checksum();
    for (int i = 0; i < 4; i++)
        if (image[8+i] != (uint8_t)(crc >> (i * 8))) return false;
    return bt_unpack_stream(image + HEADER, PAYLOAD, staged, CELLS) == CELLS;
}

/* Lock the new inode before publishing it. Readers attaching to either
 * generation cannot take ownership while this VM is running. Never replace
 * an unrelated file, including a pathname changed after initial attach. */
static bool publish(const bt_word *words)
{
    if (bt_pack_stream(words, CELLS, image + HEADER, PAYLOAD) != PAYLOAD) return false;
    memcpy(image, magic, sizeof(magic));
    uint32_t crc = checksum();
    for (int i = 0; i < 4; i++) image[8+i] = (uint8_t)(crc >> (i * 8));

    size_t length = strlen(path);
    char *tmp = malloc(length + 12);
    if (!tmp) return false;
    memcpy(tmp, path, length);
    strcpy(tmp + length, ".tmp.XXXXXX");
    int fd = mkstemp(tmp);
    bool ok = false;
    if (fd >= 0 && !flock(fd, LOCK_EX | LOCK_NB) && transfer(fd, true) && !fsync(fd)) {
        if (backing < 0) {
            ok = link(tmp, path) == 0;
        } else {
            struct stat old, current;
            ok = !fstat(backing, &old) && !lstat(path, &current) &&
                 old.st_nlink == 1 && old.st_ino == current.st_ino &&
                 old.st_dev == current.st_dev && !rename(tmp, path);
        }
    }
    if (fd >= 0 && (!ok || backing < 0)) unlink(tmp);
    if (ok) {
        if (backing >= 0) close(backing);
        backing = fd;
        char *slash = strrchr(tmp, '/');
        if (slash) slash[1] = '\0';
        int dir = open(slash ? tmp : ".", O_RDONLY | O_DIRECTORY);
        /* A published generation is already visible. Never roll the guest
         * back after rename if the host cannot sync directory metadata. */
        if (dir < 0 || fsync(dir)) perror("k3vm: disk directory sync");
        if (dir >= 0) close(dir);
    } else if (fd >= 0) close(fd);
    free(tmp);
    return ok;
}

bool k3_io_disk_attach(const char *name)
{
    if (!name) {
        if (backing >= 0) close(backing);
        backing = -1;
        free(path);
        path = NULL;
        k3_disk_reset();
        return true;
    }
    if (backing >= 0 || !*name || transaction) return false;
    path = strdup(name);
    if (!path) return false;
    int fd = open(name, O_RDWR | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0 && errno == ENOENT) {
        memset(staged, 0, sizeof(staged));
        if (publish(staged)) memcpy(media, staged, sizeof(media));
    } else if (fd >= 0) {
        if (!flock(fd, LOCK_EX | LOCK_NB) && load_image(fd)) {
            backing = fd;
            memcpy(media, staged, sizeof(media));
        } else close(fd);
    }
    if (backing >= 0) return true;
    free(path);
    path = NULL;
    return false;
}

bool k3_disk_persistent(void)
{
    return backing >= 0;
}

void k3_disk_reset(void)
{
    transaction = false;
    if (backing < 0) memset(media, 0, sizeof(media));
}

static bool commit(void)
{
    transaction = false;
    if (backing >= 0 && !publish(staged)) return false;
    memcpy(media, staged, sizeof(media));
    return true;
}

bool k3_disk_command(k3_vm *vm, int64_t cmd, int64_t sector, k3_addr addr, int64_t count)
{
    if (!vm) return false;
    if (cmd == K3_DISK_CMD_BEGIN) {
        if (transaction) return false;
        memcpy(staged, media, sizeof(media));
        transaction = true;
        return true;
    }
    if (cmd == K3_DISK_CMD_ABORT) {
        transaction = false;
        return true;
    }
    if (cmd == K3_DISK_CMD_SYNC) return !transaction || commit();
    if (sector < 0 || sector >= K3_DISK_MAX_SECTORS || count <= 0 ||
        count > K3_DISK_SECTOR_WORDS || !k3_address_range(addr, (uint64_t)count))
        return false;
    size_t offset = (size_t)sector * K3_DISK_SECTOR_WORDS;
    if (cmd == K3_DISK_CMD_READ)
        return k3_vm_dma_write(vm, addr, (transaction ? staged : media) + offset, (size_t)count);
    if (cmd != K3_DISK_CMD_WRITE) return false;
    if (!transaction && backing < 0)
        return k3_vm_dma_read(vm, addr, media + offset, (size_t)count);
    if (!transaction) memcpy(staged, media, sizeof(media));
    if (!k3_vm_dma_read(vm, addr, staged + offset, (size_t)count)) return false;
    return transaction || commit();
}
