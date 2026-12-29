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

#define HEADER 12
#define SECTOR_BYTES (K3_DISK_SECTOR_WORDS / 4 * 27)
#define IMAGE_SIZE (HEADER + K3_DISK_MAX_SECTORS * SECTOR_BYTES)
#define LEGACY_SIZE (HEADER + 256 * SECTOR_BYTES)
_Static_assert(K3_DISK_SECTOR_WORDS == 64 && K3_DISK_MAX_SECTORS <= 65535,
               "K3D geometry");
static const uint8_t magic[8] = {'K','3','D',2,27,64,
                                  K3_DISK_MAX_SECTORS % 256, K3_DISK_MAX_SECTORS / 256};
static const uint8_t legacy[8] = {'K','3','D',1,27,64,0,1};
/* Sector boundaries coincide with packed group boundaries. Keep both
 * generations packed and only convert the sector participating in DMA. */
static uint8_t images[2][IMAGE_SIZE];
static uint8_t *media = images[0], *staged = images[1];
static int backing = -1;
static char *path;
static bool transaction;

static uint32_t checksum(const uint8_t *image, size_t size)
{
    static uint32_t table[256];
    if (!table[1]) {
        for (unsigned i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int b = 0; b < 8; b++)
                c = (c >> 1) ^ ((c & 1) ? UINT32_C(0xedb88320) : 0);
            table[i] = c;
        }
    }
    uint32_t crc = UINT32_MAX;
    for (size_t i = HEADER; i < size; i++)
        crc = (crc >> 8) ^ table[(crc ^ image[i]) & 255];
    return ~crc;
}

static bool transfer(int fd, bool writing, size_t size)
{
    for (size_t at = 0; at < size;) {
        ssize_t n = writing ? write(fd, staged + at, size - at) :
                              read(fd, staged + at, size - at);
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
        (st.st_size != IMAGE_SIZE && st.st_size != LEGACY_SIZE)) return false;
    size_t size = (size_t)st.st_size;
    if (!transfer(fd, false, size) ||
        memcmp(staged, size == LEGACY_SIZE ? legacy : magic, sizeof(magic))) return false;
    uint32_t crc = checksum(staged, size);
    for (int i = 0; i < 4; i++)
        if (staged[8+i] != (uint8_t)(crc >> (i * 8))) return false;
    /* Four trit pairs per octet, no padding. Reject reserved 11 pairs
     * even if the checksum matches. Never rewrite a legacy file on open. */
    for (size_t i = HEADER; i < size; i++)
        if (staged[i] & (staged[i] >> 1) & 0x55u) return false;
    if (size < IMAGE_SIZE) memset(staged + size, 0, IMAGE_SIZE - size);
    return true;
}

/* Lock the new inode before publishing it. Readers attaching to either
 * generation cannot take ownership while this VM is running. Never replace
 * an unrelated file, including a pathname changed after initial attach. */
static bool publish(void)
{
    memcpy(staged, magic, sizeof(magic));
    uint32_t crc = checksum(staged, IMAGE_SIZE);
    for (int i = 0; i < 4; i++) staged[8+i] = (uint8_t)(crc >> (i * 8));

    size_t length = strlen(path);
    char *tmp = malloc(length + 12);
    if (!tmp) return false;
    memcpy(tmp, path, length);
    strcpy(tmp + length, ".tmp.XXXXXX");
    int fd = mkstemp(tmp);
    bool ok = false;
    if (fd >= 0 && !flock(fd, LOCK_EX | LOCK_NB) && transfer(fd, true, IMAGE_SIZE) && !fsync(fd)) {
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
        memset(staged, 0, IMAGE_SIZE);
        if (publish()) memcpy(media, staged, IMAGE_SIZE);
    } else if (fd >= 0) {
        if (!flock(fd, LOCK_EX | LOCK_NB) && load_image(fd)) {
            backing = fd;
            memcpy(media, staged, IMAGE_SIZE);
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
    if (backing < 0) memset(media, 0, IMAGE_SIZE);
}

static bool commit(void)
{
    transaction = false;
    if (backing >= 0 && !publish()) return false;
    uint8_t *previous = media;
    media = staged;
    staged = previous;
    return true;
}

bool k3_disk_command(k3_vm *vm, int64_t cmd, int64_t sector, k3_addr addr, int64_t count)
{
    if (!vm) return false;
    if (cmd == K3_DISK_CMD_BEGIN) {
        if (transaction) return false;
        memcpy(staged, media, IMAGE_SIZE);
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
    size_t offset = HEADER + (size_t)sector * SECTOR_BYTES;
    uint8_t *current = transaction ? staged : media;
    bt_word words[K3_DISK_SECTOR_WORDS];
    if (cmd != K3_DISK_CMD_READ && cmd != K3_DISK_CMD_WRITE) return false;
    if (cmd == K3_DISK_CMD_READ || count < K3_DISK_SECTOR_WORDS) {
        if (bt_unpack_stream(current + offset, SECTOR_BYTES, words,
                             K3_DISK_SECTOR_WORDS) != K3_DISK_SECTOR_WORDS) return false;
    }
    if (cmd == K3_DISK_CMD_READ)
        return k3_vm_dma_write(vm, addr, words, (size_t)count);
    uint8_t packed[SECTOR_BYTES];
    if (!k3_vm_dma_read(vm, addr, words, (size_t)count) ||
        bt_pack_stream(words, K3_DISK_SECTOR_WORDS, packed, sizeof(packed)) != SECTOR_BYTES)
        return false;
    if (!transaction && backing < 0) {
        memcpy(media + offset, packed, sizeof(packed));
        return true;
    }
    if (!transaction) memcpy(staged, media, IMAGE_SIZE);
    memcpy(staged + offset, packed, sizeof(packed));
    return transaction || commit();
}
