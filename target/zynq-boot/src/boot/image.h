/*
 * image.h: exports of image.c: the partition table of a full flash image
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

#ifndef __ZYNQ_BOOT_BOOT_IMAGE_H__
#define __ZYNQ_BOOT_BOOT_IMAGE_H__

#include <stdint.h>

#include "common/common.h"
#include "common/post.h"

/*
 * The partition tables in Xilinx's format (UG585 6.3; their bootgen for
 * the Zynq-7000): offsets and lengths in 32-bit words, addresses in bytes,
 * each header 64 bytes. zynq-boot reserves them in its own boot header
 * (boot_header.c) for exactly the partitions of the chain: itself, the
 * bitstream and linux.img (IMAGE_PARTITIONS), with the static parts
 * filled at build time; bootgen fills the rest (DC-ARCH-BOOT-006).
 */
#define IMAGE_PARTITIONS   3u
#define IMAGE_HT_VERSION   0x01020000u
#define IMAGE_DEST_PS      1u           /* attributes bits 6:4 */
#define IMAGE_DEST_PL      2u
#define IMAGE_DEST_SHIFT   4u

/* The image header table. */
struct image_header_table {
    uint32_t version;               /* IMAGE_HT_VERSION */
    uint32_t partitions;            /* partition headers in use */
    uint32_t partition_headers;     /* the first, words */
    uint32_t image_headers;         /* the first, words */
    uint32_t certificate;           /* header certificate, words; 0: none */
    uint32_t reserved[11];
} PACKED32;

/* One image header: a partition's name. */
struct image_header {
    uint32_t next;                  /* next image header, words; 0: last */
    uint32_t partition_header;      /* its partition header, words */
    uint32_t reserved;
    uint32_t partitions;            /* 1 */
    uint32_t name[12];              /* 4-byte groups reversed, NUL-ended */
} PACKED32;

/* One partition header; the list ends with one of zeros but for its
   checksum. */
struct partition_header {
    uint32_t encrypted_words;       /* 0x00 */
    uint32_t plain_words;           /* 0x04 */
    uint32_t total_words;           /* 0x08 */
    uint32_t load;                  /* 0x0C load address */
    uint32_t entry;                 /* 0x10 execution address */
    uint32_t data_offset;           /* 0x14 words from the flash's start */
    uint32_t attributes;            /* 0x18 destination in bits 6:4 */
    uint32_t sections;              /* 0x1C */
    uint32_t checksum_offset;       /* 0x20 */
    uint32_t image_header;          /* 0x24 words */
    uint32_t certificate;           /* 0x28 words; 0: none */
    uint32_t reserved[4];           /* 0x2C */
    uint32_t checksum;              /* 0x3C inverted sum of the 15 above */
} PACKED32;

_Static_assert(sizeof(struct image_header_table) == 64, "Xilinx's image header table");
_Static_assert(sizeof(struct image_header) == 64, "Xilinx's image header");
_Static_assert(sizeof(struct partition_header) == 64, "Xilinx's partition header");

/* One container in the image: where it is (bytes from the image's start),
   how long, where it goes and, for linux.img, where the kernel starts. */
struct image_part {
    uint32_t offset;
    uint32_t length;
    uint32_t load;
    uint32_t entry;
} PACKED32;

/* What a full image holds besides zynq-boot itself. */
struct image {
    struct image_part bitstream;        /* length 0: none */
    struct image_part linux;            /* length 0: none (the PL only) */
} PACKED32;

/* The boot header with its tables: the image's first bytes, before the
   loader's own (boot_header.c). */
#define IMAGE_TABLES_SIZE  0xAC0u

/* The image module's POST codes (post.h): the tables broken, the image's
   offset of the fault in the alive marker's detail; the bitstream's
   staging buffer in DDR, booted from a card, over linux.img. */
#define IMAGE_ERR_TABLE  POST_CODE(POST_IMAGE, 0x01)
#define IMAGE_ERR_STAGE  POST_CODE(POST_IMAGE, 0x02)

/* The results of image_find. */
enum image_status {
    IMAGE_OK       = 0,
    IMAGE_NONE     = 1,     /* The loader alone (its table lists itself). */
    IMAGE_BAD      = 2,     /* A table, but broken (*where says where). */
};

/* Reads the partition table in the boot header, through its words 0x098
   and 0x09C, from the image's first tables_size bytes at the address
   tables (the flash's window, or the boot header read from a card),
   checks it, every container inside the image's image_size bytes, and
   fills found. On IMAGE_BAD, *where is the image's offset of the fault. */
enum image_status image_find(uintptr_t tables, uint32_t tables_size, uint32_t image_size,
                             struct image *found, uint32_t *where);

#endif /* __ZYNQ_BOOT_BOOT_IMAGE_H__ */
