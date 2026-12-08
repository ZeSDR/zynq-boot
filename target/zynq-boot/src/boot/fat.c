/*
 * fat.c: finds BOOT.BIN on the card's FAT32 volume and reads it
 *
 * Copyright (c) 2026 Milosch Meriac <meriac@bitqan.ae>
 *    developed at Bitqan Systems Design (bitqan.ae)
 *         From Idea to Manufacturable Product
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * Of FAT32 only what finds one file (DC-ARCH-BOOT-021; Microsoft's FAT32
 * File System Specification 1.03): the MBR's first partition of type 0x0B
 * or 0x0C, its boot sector, the root directory's cluster chain, the 8.3
 * entry "BOOT    BIN", and that file's cluster chain as runs of
 * consecutive blocks. Every field read from the card is checked against
 * the volume before it is used: no chain leaves the volume or runs on
 * without end, and no sum of what the card claims can wrap. The card is
 * read a block at a time into one buffer, which remembers its block.
 * Plain C over sd_read: the offline tests build it on the host.
 */

#include "boot/fat.h"
#include "drivers/sd.h"

/* The MBR (block 0): its signature, the first partition's entry, its type
   (FAT32 with CHS or LBA addresses), first block and size. */
#define MBR_SIGNATURE_AT     510u
#define MBR_SIGNATURE        0xAA55u
#define MBR_PART1            446u
#define MBR_TYPE             (MBR_PART1 + 4u)
#define MBR_TYPE_FAT32       0x0Bu
#define MBR_TYPE_FAT32_LBA   0x0Cu
#define MBR_START            (MBR_PART1 + 8u)
#define MBR_SIZE             (MBR_PART1 + 12u)

/* The FAT32 boot sector's fields (the BPB). */
#define BPB_BYTES_PER_SEC    11u
#define BPB_SEC_PER_CLUS     13u
#define BPB_RESERVED         14u
#define BPB_NUM_FATS         16u
#define BPB_ROOT_ENTRIES     17u
#define BPB_TOTAL16          19u
#define BPB_FAT_SIZE16       22u
#define BPB_TOTAL32          32u
#define BPB_FAT_SIZE32       36u
#define BPB_ROOT_CLUSTER     44u
#define FAT32_MIN_CLUSTERS   65525u
#define FAT32_MAX_CLUSTERS   0x0FFFFFF5u

/* The FAT's entries: 28 bits, 4 bytes each; the end of a chain. */
#define FAT_ENTRY_SIZE       4u
#define FAT_ENTRY_MASK       0x0FFFFFFFu
#define FAT_END              0x0FFFFFF8u
#define FAT_FIRST_CLUSTER    2u

/* A directory's entries: 32 bytes, the 8.3 name, the attributes (a long
   name's part, a volume label, a directory), the first cluster's halves,
   the size; a first byte 0 ends the directory, 0xE5 marks a deleted
   entry. */
#define DIR_ENTRY_SIZE       32u
#define DIR_NAME_SIZE        11u
#define DIR_ATTR             11u
#define DIR_ATTR_LONG_NAME   0x0Fu
#define DIR_ATTR_SKIP        0x18u          /* volume label, directory */
#define DIR_CLUSTER_HIGH     20u
#define DIR_CLUSTER_LOW      26u
#define DIR_SIZE             28u
#define DIR_END              0x00u
#define DIR_DELETED          0xE5u
#define DIR_SIZE_MAX         0x00200000u    /* A directory's 65 536 entries. */

/* BOOT.BIN is below 2 GiB, so that no offset of it in bytes, nor a run's
   length, can wrap 32 bits. */
#define FAT_SIZE_MAX         0x80000000u

#define NO_BLOCK             0xFFFFFFFFu

static const char bootbin[DIR_NAME_SIZE + 1] = "BOOT    BIN";  /* The 8.3 name and its NUL. */

/* The volume: where its FAT and its data begin, its cluster's blocks, its
   number of clusters and its root directory's first cluster. */
static struct {
    uint32_t fat_lba;
    uint32_t data_lba;
    uint32_t cluster_blocks;
    uint32_t clusters;
    uint32_t root_cluster;
} vol;

/* One block of the card and its number; fat_open_bootbin empties it, so
   that nothing of it lives in .data. */
static uint32_t block[SD_BLOCK_SIZE / 4];
static uint32_t block_lba;

/* The card's block lba in block[], read unless it is there already. */
static uint32_t read_block(uint32_t lba)
{
    uint32_t err;

    if (lba == block_lba)
        return FAT_OK;
    block_lba = NO_BLOCK;
    err = sd_read(lba, 0, (uintptr_t)block, SD_BLOCK_SIZE);
    if (err == FAT_OK)
        block_lba = lba;
    return err;
}

/* Little-endian fields of block[]. */
static uint32_t le8(uint32_t at)
{
    return ((const uint8_t *)block)[at];
}

static uint32_t le16(uint32_t at)
{
    return le8(at) | le8(at + 1) << 8;
}

static uint32_t le32(uint32_t at)
{
    return le16(at) | le16(at + 2) << 16;
}

/* Non-zero if cluster is a cluster of the volume. */
static int cluster_valid(uint32_t cluster)
{
    return cluster >= FAT_FIRST_CLUSTER && cluster - FAT_FIRST_CLUSTER < vol.clusters;
}

/* The first block of a valid cluster. */
static uint32_t cluster_lba(uint32_t cluster)
{
    return vol.data_lba + (cluster - FAT_FIRST_CLUSTER) * vol.cluster_blocks;
}

/* The FAT's entry of a valid cluster into *next. */
static uint32_t fat_next(uint32_t cluster, uint32_t *next)
{
    uint32_t at = cluster * FAT_ENTRY_SIZE;
    uint32_t err = read_block(vol.fat_lba + at / SD_BLOCK_SIZE);

    if (err)
        return err;
    *next = le32(at % SD_BLOCK_SIZE) & FAT_ENTRY_MASK;
    return FAT_OK;
}

/* The MBR's first partition, FAT32, and its boot sector into vol. */
static uint32_t volume_open(void)
{
    uint32_t err, part, part_size, total, fat_size, fats, fat_blocks, meta;

    /* The MBR's first partition. */
    err = read_block(0);
    if (err)
        return err;
    part = le32(MBR_START);
    part_size = le32(MBR_SIZE);
    if (le16(MBR_SIGNATURE_AT) != MBR_SIGNATURE
        || (le8(MBR_TYPE) != MBR_TYPE_FAT32 && le8(MBR_TYPE) != MBR_TYPE_FAT32_LBA)
        || part == 0 || part_size == 0 || part_size > NO_BLOCK - part)
        return FAT_NO_MBR;

    /* Its boot sector: FAT32 with 512-byte sectors, within the partition. */
    err = read_block(part);
    if (err)
        return err;
    vol.cluster_blocks = le8(BPB_SEC_PER_CLUS);
    total = le32(BPB_TOTAL32);
    fat_size = le32(BPB_FAT_SIZE32);
    if (le16(MBR_SIGNATURE_AT) != MBR_SIGNATURE || le16(BPB_BYTES_PER_SEC) != SD_BLOCK_SIZE
        || vol.cluster_blocks == 0 || (vol.cluster_blocks & (vol.cluster_blocks - 1))
        || le16(BPB_RESERVED) == 0 || le8(BPB_NUM_FATS) == 0 || le16(BPB_ROOT_ENTRIES) != 0
        || le16(BPB_TOTAL16) != 0 || le16(BPB_FAT_SIZE16) != 0
        || total > part_size || fat_size == 0 || fat_size > total)
        return FAT_NO_FAT32;

    /* The FATs and the data behind the reserved blocks, no sum wrapping:
       FAT32's number of clusters, each with its entry in the FAT. */
    fats = le8(BPB_NUM_FATS);
    fat_blocks = fats * fat_size;
    meta = le16(BPB_RESERVED) + fat_blocks;
    if (fat_blocks / fats != fat_size || meta < fat_blocks || meta >= total)
        return FAT_NO_FAT32;
    vol.fat_lba = part + le16(BPB_RESERVED);
    vol.data_lba = part + meta;
    vol.clusters = (total - meta) / vol.cluster_blocks;
    vol.root_cluster = le32(BPB_ROOT_CLUSTER);
    if (vol.clusters < FAT32_MIN_CLUSTERS || vol.clusters > FAT32_MAX_CLUSTERS
        || (vol.clusters + FAT_FIRST_CLUSTER + SD_BLOCK_SIZE / FAT_ENTRY_SIZE - 1)
           / (SD_BLOCK_SIZE / FAT_ENTRY_SIZE) > fat_size)
        return FAT_NO_FAT32;
    return FAT_OK;
}

/* Non-zero if the directory entry at `at` of block[] is BOOT.BIN's. */
static int is_bootbin(uint32_t at)
{
    uint32_t i, attr = le8(at + DIR_ATTR);

    if (attr == DIR_ATTR_LONG_NAME || (attr & DIR_ATTR_SKIP))
        return 0;
    for (i = 0; i < DIR_NAME_SIZE; i++)
        if (le8(at + i) != (uint8_t)bootbin[i])
            return 0;
    return 1;
}

/* BOOT.BIN's entry in the root directory: its first cluster and size. */
static uint32_t find_bootbin(uint32_t *first, uint32_t *size)
{
    uint32_t cluster = vol.root_cluster, err, walked, b, at;
    uint32_t most = DIR_SIZE_MAX / (vol.cluster_blocks * SD_BLOCK_SIZE);

    /* The root directory's clusters, at most a directory's size of them. */
    for (walked = 0; walked < most; walked++) {
        if (!cluster_valid(cluster))
            return FAT_BAD_CHAIN;
        for (b = 0; b < vol.cluster_blocks; b++) {
            err = read_block(cluster_lba(cluster) + b);
            if (err)
                return err;
            for (at = 0; at < SD_BLOCK_SIZE; at += DIR_ENTRY_SIZE) {
                if (le8(at) == DIR_END)
                    return FAT_NO_FILE;
                if (le8(at) != DIR_DELETED && is_bootbin(at)) {
                    *first = le16(at + DIR_CLUSTER_HIGH) << 16 | le16(at + DIR_CLUSTER_LOW);
                    *size = le32(at + DIR_SIZE);
                    return FAT_OK;
                }
            }
        }
        err = fat_next(cluster, &cluster);
        if (err)
            return err;
        if (cluster >= FAT_END)
            return FAT_NO_FILE;
    }
    return FAT_BAD_CHAIN;
}

/* file's chain from first, exactly as many clusters as its size needs,
   merged into runs of consecutive blocks. */
static uint32_t chain_runs(struct fat_file *file, uint32_t first)
{
    uint32_t cluster_bytes = vol.cluster_blocks * SD_BLOCK_SIZE;
    uint32_t need = file->size / cluster_bytes + (file->size % cluster_bytes != 0);
    uint32_t cluster = first, i, err, lba;
    struct fat_run *run = 0;

    if (need > vol.clusters)
        return FAT_BAD_CHAIN;
    file->runs = 0;
    for (i = 0; i < need; i++) {
        /* The cluster into the last run, or a run of its own. */
        if (!cluster_valid(cluster))
            return FAT_BAD_CHAIN;
        lba = cluster_lba(cluster);
        if (run && run->lba + run->blocks == lba) {
            run->blocks += vol.cluster_blocks;
        } else {
            if (file->runs == FAT_RUNS)
                return FAT_FRAGMENTED;
            run = &file->run[file->runs++];
            run->lba = lba;
            run->blocks = vol.cluster_blocks;
        }

        /* The next cluster; behind the last, the chain's end. */
        err = fat_next(cluster, &cluster);
        if (err)
            return err;
        if ((cluster >= FAT_END) != (i + 1 == need))
            return FAT_BAD_CHAIN;
    }
    return FAT_OK;
}

/* See fat.h. */
uint32_t fat_open_bootbin(struct fat_file *file)
{
    uint32_t err, first = 0;

    block_lba = NO_BLOCK;
    file->size = file->runs = 0;
    err = volume_open();
    if (!err)
        err = find_bootbin(&first, &file->size);
    if (err)
        return err;
    if (file->size == 0 || file->size >= FAT_SIZE_MAX)
        return FAT_NO_FILE;
    return chain_runs(file, first);
}

/* See fat.h. */
uint32_t fat_read(const struct fat_file *file, uint32_t offset, uintptr_t dest, uint32_t length)
{
    uint32_t lba_in_run = offset / SD_BLOCK_SIZE, skip = offset % SD_BLOCK_SIZE, i, err;

    if (offset > file->size || length > file->size - offset)
        return FAT_OUTSIDE;

    /* Each run's part of the request, one read a run. */
    for (i = 0; i < file->runs && length; i++) {
        const struct fat_run *run = &file->run[i];
        uint32_t part;

        if (lba_in_run >= run->blocks) {
            lba_in_run -= run->blocks;
            continue;
        }
        part = (run->blocks - lba_in_run) * SD_BLOCK_SIZE - skip;
        if (part > length)
            part = length;
        err = sd_read(run->lba + lba_in_run, skip, dest, part);
        if (err)
            return err;
        dest += part;
        length -= part;
        lba_in_run = skip = 0;
    }
    return length ? FAT_OUTSIDE : FAT_OK;
}
