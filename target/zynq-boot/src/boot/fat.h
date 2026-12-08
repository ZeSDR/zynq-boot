/*
 * fat.h: exports of fat.c: BOOT.BIN on the card's FAT32 volume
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

#ifndef __ZYNQ_BOOT_BOOT_FAT_H__
#define __ZYNQ_BOOT_BOOT_FAT_H__

#include <stdint.h>

#include "common/post.h"

/* The runs of consecutive blocks BOOT.BIN may lie in (DC-ARCH-BOOT-021). */
#define FAT_RUNS  16u

/* Why BOOT.BIN was not found or read: the FAT module's POST codes
   (post.h); the card's own (sd.h) are passed on. */
enum fat_error {
    FAT_OK         = 0,
    FAT_NO_MBR     = POST_CODE(POST_FAT, 0x01),     /* No MBR, or its first partition is no FAT32. */
    FAT_NO_FAT32   = POST_CODE(POST_FAT, 0x02),     /* The partition's boot sector is no FAT32 volume's. */
    FAT_NO_FILE    = POST_CODE(POST_FAT, 0x03),     /* No BOOT.BIN in the root directory, or an empty one. */
    FAT_BAD_CHAIN  = POST_CODE(POST_FAT, 0x04),     /* A cluster chain broken, too long or too short. */
    FAT_FRAGMENTED = POST_CODE(POST_FAT, 0x05),     /* BOOT.BIN in more than FAT_RUNS runs. */
    FAT_OUTSIDE    = POST_CODE(POST_FAT, 0x06),     /* A read beyond BOOT.BIN's end. */
};

/* One run of BOOT.BIN: consecutive blocks of the card. */
struct fat_run {
    uint32_t lba;
    uint32_t blocks;
};

/* BOOT.BIN: its size in bytes and its runs, in the file's order. */
struct fat_file {
    uint32_t size;
    uint32_t runs;
    struct fat_run run[FAT_RUNS];
};

/* Finds BOOT.BIN in the root directory of the card's first partition,
   FAT32, and fills file with its size and runs. */
uint32_t fat_open_bootbin(struct fat_file *file);

/* Reads length bytes of file from offset on into dest (sd_read's
   alignment). */
uint32_t fat_read(const struct fat_file *file, uint32_t offset, uintptr_t dest, uint32_t length);

#endif /* __ZYNQ_BOOT_BOOT_FAT_H__ */
