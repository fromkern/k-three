/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/blkdev.h>
#include <linux/bio.h>
#include <linux/sbitmap.h>

static bool collect(struct sbitmap *map, unsigned int index, void *data)
{
    unsigned long *seq = data;
    *seq = *seq * 100UL + index;
    return index != 1;
}

int k3_bio_ops(void);
int k3_bio_ops(void)
{
    static struct bio bio;
    static struct sbitmap_word words[2];
    struct sbitmap map = { .depth = 32, .shift = 3, .map_nr = 2, .map = words };
    unsigned long seq = 0;
    bio.bi_opf.operation = REQ_OP_DISCARD;
    bio.bi_opf.flags = REQ_POLLED | REQ_SYNC;
    bio_set_flag(&bio, BIO_CLONED);
    bio_set_flag(&bio, BIO_EMULATES_ZONE_APPEND);
    bio_clear_flag(&bio, BIO_CLONED);
    bio_clear_polled(&bio);
    if (bio_flagged(&bio, BIO_CLONED) || !bio_flagged(&bio, BIO_EMULATES_ZONE_APPEND) ||
        bio.bi_opf.flags != REQ_SYNC || bio_op(&bio) != REQ_OP_DISCARD) return 1;
    bio.bi_iter.bi_sector.low = 0UL - 1UL;
    bio.bi_iter.bi_size = 1025;
    sector_t end = bio_end_sector(&bio);
    if (end.high != 1 || end.low != 1 || bio_sectors(&bio) != 2) return 2;
    bio_advance_iter_single(&bio, &bio.bi_iter, 512);
    if (bio.bi_iter.bi_sector.high != 1 || bio.bi_iter.bi_sector.low ||
        bio.bi_iter.bi_size != 513) return 3;
    if (sbitmap_calculate_shift(108) != 3 || sbitmap_calculate_shift(107) != 2 ||
        sbitmap_calculate_shift(4) != 0) return 4;
    sbitmap_set_bit(&map, 1);
    sbitmap_set_bit(&map, 26);
    sbitmap_set_bit(&map, 27);
    sbitmap_set_bit(&map, 31);
    sbitmap_deferred_clear_bit(&map, 27);
    __sbitmap_for_each_set(&map, 26, collect, &seq);
    if (seq != 263101 || !sbitmap_test_bit(&map, 27)) return 5;
    static struct block_device dev;
    atomic_set(&dev.__bd_flags, 251);
    bdev_set_flag(&dev, BD_WRITE_HOLDER);
    bdev_set_flag(&dev, BD_READ_ONLY);
    bdev_clear_flag(&dev, BD_WRITE_HOLDER);
    if (bdev_partno(&dev) != 251 || !bdev_test_flag(&dev, BD_READ_ONLY) ||
        bdev_test_flag(&dev, BD_WRITE_HOLDER)) return 6;
    dev.bd_nr_sectors.low = 1;
    dev.bd_nr_sectors.high = 1;
    loff_t size = bdev_nr_bytes(&dev);
    if (size.low != 512 || size.high != 512) return 7;
    if (blk_boundary_sectors_left(dev.bd_nr_sectors, 3) != 2 ||
        blk_boundary_sectors_left(dev.bd_nr_sectors, 8) != 4) return 8;
    if (!blk_op_is_passthrough((blk_opf_t){ REQ_OP_DRV_OUT, REQ_POLLED }) ||
        blk_op_is_passthrough(bio.bi_opf)) return 9;
    return 0;
}
