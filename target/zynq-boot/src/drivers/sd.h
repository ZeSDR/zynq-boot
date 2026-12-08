/*
 * sd.h: exports of sd.c: the SD controller, the card and its reads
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

#ifndef __ZYNQ_BOOT_DRIVERS_SD_H__
#define __ZYNQ_BOOT_DRIVERS_SD_H__

#include <stdint.h>

#include "common/post.h"

/* A block of the card, the unit of its addresses and its reads. */
#define SD_BLOCK_SIZE  512u

/* Why the card failed: the SD module's POST codes (post.h). */
enum sd_error {
    SD_OK          = 0,
    SD_NO_CLOCK    = POST_CODE(POST_SD, 0x01),  /* The controller's reset or clock did not settle. */
    SD_NO_RESPONSE = POST_CODE(POST_SD, 0x02),  /* A command failed: its index << 16 | the error bits in detail. */
    SD_NO_CARD     = POST_CODE(POST_SD, 0x03),  /* No SD memory card became ready. */
    SD_READ_ERROR  = POST_CODE(POST_SD, 0x04),  /* A read failed: the error bits in detail. */
    SD_READ_SLOW   = POST_CODE(POST_SD, 0x05),  /* A read did not end in time. */
    SD_BAD_REQUEST = POST_CODE(POST_SD, 0x06),  /* A read neither word aligned nor in whole words, or beyond an SDSC card's addresses. */
};

/* What sd_init found and set (DC-ARCH-BOOT-021, -022). */
struct sd_card {
    uint32_t hz;            /* The card's clock. */
    uint8_t high_capacity;  /* SDHC: block addresses; else SDSC: bytes. */
    uint8_t high_speed;     /* Switched to high speed (CMD6). */
    uint8_t taken_over;     /* As the BootROM left it, not initialised anew. */
};

/* The controller reset and set up, the card taken over from the BootROM
   or, failing that, initialised in full, 4 bits wide, at high speed's
   clock where the card offers it; with safe, at default speed's from the
   start. What it found is copied into found, for the console's line; the
   module keeps the card's state of its own. */
uint32_t sd_init(int safe, struct sd_card *found);

/* Reads length bytes into dest, from skip bytes into the card's block lba
   on (skip below SD_BLOCK_SIZE), through the ADMA2: dest, skip and length
   in whole words; what the blocks hold outside the request is read into
   a discard buffer. */
uint32_t sd_read(uint32_t lba, uint32_t skip, uintptr_t dest, uint32_t length);

/* Default speed's clock from here on: the new clock in Hz, or 0 where the
   clock was not faster or cannot be set. */
uint32_t sd_fall_back(void);

#endif /* __ZYNQ_BOOT_DRIVERS_SD_H__ */
