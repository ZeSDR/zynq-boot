/*
 * boot_header.c: the BootROM's boot header at flash offset 0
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
 * The header the BootROM reads at flash offset 0 (UG585 6.3.2, Table 6-5):
 * a non-encrypted image at offset 0xAC0, copied to on-chip RAM at 0 and
 * started there. boot.ld puts this section first in the flash image
 * (KEEP). Between the BootROM's part (0x000-0x8BF) and the image lie
 * Xilinx's partition tables (image.h), reserved for the chain's three
 * partitions: zynq-boot itself, the bitstream and linux.img
 * (DC-ARCH-BOOT-006). Their static parts are filled here: the table's
 * offsets (words 0x098, 0x09C), the image header table, zynq-boot's own
 * image and partition header, the other image headers' links and the
 * closing null header; the table lists zynq-boot alone. bootgen fills the
 * rest in the flash image. Words only the linker knows (the image's
 * length, the header's and zynq-boot's partition header's checksums) come
 * from boot.ld's symbols, whose expressions use the same values as
 * below.
 */

#include <stddef.h>
#include <stdint.h>

#include "common/common.h"
#include "boot/image.h"
#include "cpu/vectors.h"

#define WIDTH_DETECTION  0xAA995566u    /* Quad-SPI width detection. */
#define IMAGE_ID         0x584C4E58u    /* "XLNX" */
#define NOT_ENCRYPTED    0x00000000u    /* Neither eFuse nor BBRAM key. */
#define REGISTER_LIST_END 0xFFFFFFFFu   /* An address that ends the list. */

/* Symbols of boot.ld: their addresses are the values. */
extern const char __image_size[], __image_words[], __header_checksum[];
extern const char __fsbl_partition_checksum[];

/* The tables' places in the header (boot.ld's IMAGE_HEADERS and
   PARTITION_HEADERS, which its checksum uses, are the same). */
#define TABLE_OFFSET          0x8C0u
#define IMAGE_HEADERS         0x900u
#define PARTITION_HEADERS     0x9C0u
#define WORDS(offset)         ((offset) / 4u)

/* Four characters of an image header's name as one word: the format
   stores the name in big-endian words (Xilinx's bootgen -read shows a
   plain string scrambled, "qnyzoob-" for "zynq-boo"). */
#define NAME4(a, b, c, d)     ((uint32_t)(a) << 24 | (uint32_t)(b) << 16 | (uint32_t)(c) << 8 | (d))

/* One entry of the register list the BootROM writes before copying the
   image; this loader uses none. */
struct register_init {
    uint32_t address;
    uint32_t value;
} PACKED32;

/* The header, word by word in UG585's order; the comments give each
   field's offset in the flash. Packed, so no padding can come between the
   fields. */
struct boot_header {
    uint32_t xip_vectors[8];            /* 0x000 for execute-in-place only */
    uint32_t width_detection;           /* 0x020 */
    uint32_t image_id;                  /* 0x024 */
    uint32_t encryption;                /* 0x028 */
    uint32_t user;                      /* 0x02C */
    uint32_t source_offset;             /* 0x030 where the image starts */
    uint32_t image_length;              /* 0x034 what the BootROM copies */
    uint32_t reserved_038;              /* 0x038 */
    uint32_t start_of_execution;        /* 0x03C */
    uint32_t total_length;              /* 0x040 */
    uint32_t reserved_044;              /* 0x044 */
    uint32_t checksum;                  /* 0x048 over 0x020-0x044 */
    uint32_t user_area[19];             /* 0x04C */
    uint32_t image_header_table;        /* 0x098 the table's offset */
    uint32_t partition_header_table;    /* 0x09C the partition headers' */
    struct register_init registers[256]; /* 0x0A0 written before the copy */
    uint32_t reserved_8a0[8];           /* 0x8A0 */
    struct image_header_table table;    /* 0x8C0 */
    struct image_header images[IMAGE_PARTITIONS];               /* 0x900 */
    struct partition_header partitions[IMAGE_PARTITIONS + 1];   /* 0x9C0, + the null header */
} PACKED32;                             /* 0xAC0 the image */

/*
 * Compile-time checks of the layout: the compiler places the fields itself
 * (and could pad between them), while the BootROM reads each word at a
 * fixed offset. Each assert compares a field's offset with UG585's table
 * and stops the build if they differ, so a field added, removed or resized
 * by mistake cannot shift the header unnoticed.
 */
_Static_assert(offsetof(struct boot_header, width_detection) == 0x020, "UG585 Table 6-5");
_Static_assert(offsetof(struct boot_header, source_offset) == 0x030, "UG585 Table 6-5");
_Static_assert(offsetof(struct boot_header, start_of_execution) == 0x03C, "UG585 Table 6-5");
_Static_assert(offsetof(struct boot_header, checksum) == 0x048, "UG585 Table 6-5");
_Static_assert(offsetof(struct boot_header, image_header_table) == 0x098, "bootgen's offset");
_Static_assert(offsetof(struct boot_header, partition_header_table) == 0x09C, "bootgen's offset");
_Static_assert(offsetof(struct boot_header, registers) == 0x0A0, "UG585 Table 6-5");
_Static_assert(offsetof(struct boot_header, reserved_8a0) == 0x8A0, "UG585 Table 6-5");
_Static_assert(offsetof(struct boot_header, table) == TABLE_OFFSET, "the tables");
_Static_assert(offsetof(struct boot_header, images) == IMAGE_HEADERS, "the tables");
_Static_assert(offsetof(struct boot_header, partitions) == PARTITION_HEADERS, "the tables");
_Static_assert(sizeof(struct boot_header) == 0xAC0, "the image at 0xAC0, 64-byte aligned");

/* The header itself: kept although nothing refers to it ("used", and
   KEEP in boot.ld), placed at flash offset 0 by its section. It is only in
   the flash image, never in on-chip RAM. bootgen fills its tables in the
   flash image after the build (DC-ARCH-BOOT-006), so the values here are
   not all the ones in the flash: the loader reads them only through the
   flash window (image.c), and the object is volatile, so that no access
   through it could be folded to these initial values. */
__attribute__((section(".boot_header"), used))
static const volatile struct boot_header boot_header = {
    .xip_vectors        = { 0 },                        /* Not run in place. */
    .width_detection    = WIDTH_DETECTION,
    .image_id           = IMAGE_ID,
    .encryption         = NOT_ENCRYPTED,
    .user               = 0,
    .source_offset      = sizeof(struct boot_header),   /* The image follows. */
    .image_length       = (uint32_t)__image_size,
    .start_of_execution = (uint32_t)boot_vectors,       /* 0, in on-chip RAM. */
    .total_length       = (uint32_t)__image_size,       /* Non-secure: the same. */
    .checksum           = (uint32_t)__header_checksum,
    .image_header_table     = TABLE_OFFSET,
    .partition_header_table = PARTITION_HEADERS,
    .registers          = { [0 ... 255] = { REGISTER_LIST_END, 0 } },   /* None. */
    .table = {
        .version            = IMAGE_HT_VERSION,
        .partitions         = 1,                        /* bootgen's: up to 3. */
        .partition_headers  = WORDS(PARTITION_HEADERS),
        .image_headers      = WORDS(IMAGE_HEADERS),
    },
    .images = {
        [0] = { .partition_header = WORDS(PARTITION_HEADERS), .partitions = 1,
                .name = { NAME4('z', 'y', 'n', 'q'), NAME4('-', 'b', 'o', 'o'),
                          NAME4('t', 0, 0, 0) } },      /* next: bootgen's. */
        [1] = { .partition_header = WORDS(PARTITION_HEADERS + 0x40), .partitions = 1 },
        [2] = { .partition_header = WORDS(PARTITION_HEADERS + 0x80), .partitions = 1 },
    },
    .partitions = {
        [0] = {                                         /* zynq-boot itself. */
            .encrypted_words    = (uint32_t)__image_words,
            .plain_words        = (uint32_t)__image_words,
            .total_words        = (uint32_t)__image_words,
            .load               = (uint32_t)boot_vectors,
            .entry              = (uint32_t)boot_vectors,
            .data_offset        = WORDS(sizeof(struct boot_header)),
            .attributes         = IMAGE_DEST_PS << IMAGE_DEST_SHIFT,
            .sections           = 1,
            .image_header       = WORDS(IMAGE_HEADERS),
            .checksum           = (uint32_t)__fsbl_partition_checksum,
        },
        [IMAGE_PARTITIONS] = { .checksum = 0xFFFFFFFFu },   /* The null header. */
    },
};
