/*
 * image.c: finds and checks the partition table of a full flash image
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
 * The tables live in zynq-boot's own boot header (boot_header.c, image.h),
 * found through its words 0x098 (the image header table) and 0x09C (the
 * partition headers), as Xilinx's format has it. The build lists zynq-boot
 * alone; bootgen adds the bitstream and linux.img (DC-ARCH-BOOT-006). Each
 * partition header's last word is the inverted sum of the 15 before it.
 * Destination 2 (PL) is the bitstream; destination 1 (PS) with a load
 * address in DDR is linux.img, the other PS partition is zynq-boot
 * itself. linux.img lies in DDR, below BOARD_DDR_END, with its entry
 * inside it. The tables are read where the caller has them: in the QSPI's
 * linear window, never from offset 0 (DC-HW-E200-003), or the boot header
 * read from a card into on-chip RAM (DC-ARCH-BOOT-021).
 */

#include "boot/image.h"
#include "board.h"

#include "xil_io.h"

#define IHT_WORD          0x098u
#define PHT_WORD          0x09Cu
#define DMA_ALIGN         64u           /* DevC DMA (DC-HW-ZYNQ-005). */
#define DDR_DMA_FLOOR     0x00080000u   /* The DMA cannot write below. */
#define WORDS_MAX         (UINT32_MAX / 4u)   /* A count of words whose bytes fit 32 bits. */

/* Non-zero if offset and length lie inside size bytes, 64-byte aligned. */
static int inside(uint32_t offset, uint32_t length, uint32_t size)
{
    return offset % DMA_ALIGN == 0 && length % DMA_ALIGN == 0 && length != 0
        && offset < size && length <= size - offset;
}

/* Non-zero if a partition header's checksum holds: the inverted sum of
   its first 15 words. */
static int checksum_ok(const volatile struct partition_header *ph)
{
    const volatile uint32_t *word = (const volatile uint32_t *)ph;
    uint32_t sum = 0, i;

    for (i = 0; i < 15; i++)
        sum += word[i];
    return ph->checksum == ~sum;
}

/* See image.h. */
enum image_status image_find(uintptr_t tables, uint32_t tables_size, uint32_t image_size,
                             struct image *found, uint32_t *where)
{
    uint32_t iht_at = Xil_In32(tables + IHT_WORD), pht_at = Xil_In32(tables + PHT_WORD), i;
    const volatile struct image_header_table *iht;
    const volatile struct partition_header *ph;

    found->bitstream.length = found->linux.length = 0;
    *where = iht_at;
    if (iht_at % DMA_ALIGN || pht_at % DMA_ALIGN || iht_at >= tables_size
        || sizeof *iht > tables_size - iht_at || pht_at >= tables_size)
        return IMAGE_BAD;
    iht = (const volatile struct image_header_table *)(tables + iht_at);
    if (iht->version != IMAGE_HT_VERSION || iht->partition_headers * 4 != pht_at
        || iht->partitions == 0 || iht->partitions > IMAGE_PARTITIONS
        || iht->partitions * sizeof *ph > tables_size - pht_at)
        return IMAGE_BAD;

    ph = (const volatile struct partition_header *)(tables + pht_at);
    for (i = 0; i < iht->partitions; i++, ph++) {
        uint32_t dest = ph->attributes >> IMAGE_DEST_SHIFT & 7;
        struct image_part *part;

        *where = pht_at + i * sizeof *ph;
        if (!checksum_ok(ph))
            return IMAGE_BAD;
        part = dest == IMAGE_DEST_PL ? &found->bitstream
             : dest == IMAGE_DEST_PS && ph->load >= DDR_DMA_FLOOR ? &found->linux : 0;
        if (part == 0)
            continue;                   /* zynq-boot itself. */
        if (ph->data_offset > WORDS_MAX || ph->encrypted_words > WORDS_MAX)
            return IMAGE_BAD;
        part->offset = ph->data_offset * 4;
        part->length = ph->encrypted_words * 4;
        part->load = ph->load;
        part->entry = ph->entry;
        if (!inside(part->offset, part->length, image_size) || part->load % DMA_ALIGN)
            return IMAGE_BAD;
        if (part == &found->linux && (part->load >= BOARD_DDR_END
                                      || part->length > BOARD_DDR_END - part->load
                                      || part->entry - part->load >= part->length))
            return IMAGE_BAD;
    }
    *where = pht_at;
    return found->linux.length || found->bitstream.length ? IMAGE_OK : IMAGE_NONE;
}
