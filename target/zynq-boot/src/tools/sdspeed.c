/*
 * sdspeed.c: the card's read speed, in the diagnostics build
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
 * The card's reads as the boot makes them (DC-ARCH-BOOT-021, -022): the
 * card set up, BOOT.BIN found, the whole file read by fat_read into DDR,
 * first at the card's fastest clock, then at default speed's. Each read
 * is timed with the global timer and checksummed as flashspeed does (s1
 * the sum of the words, s2 the sum of the s1), so that the two reads, and
 * BOOT.BIN on the host, compare. Run with the data cache off: the DMA
 * writes DDR past it.
 */

#include "tools/sdspeed.h"
#include "boot/fat.h"
#include "common/common.h"
#include "drivers/sd.h"
#include "drivers/uart.h"

#define US_PER_MS      1000u

/* BOOT.BIN, its whole words but at most size bytes, read into dest at the
   card's clock hz, with its time, rate and checksum. */
static void read_timed(const struct fat_file *file, uintptr_t dest, uint32_t size, uint32_t hz)
{
    const uint32_t *p = (const uint32_t *)dest, *end;
    uint32_t length = (file->size < size ? file->size : size) & ~3u, t, us, err, s1 = 0, s2 = 0;

    t = timer_now();
    err = fat_read(file, 0, dest, length);
    us = timer_us(timer_now() - t);
    if (err) {
        printf("!sdspeed: read failed at %" PRIu32 " MHz, %04" PRIx32 "\n", hz / HZ_PER_MHZ, err);
        return;
    }
    for (end = p + length / 4; p < end; p++) {
        s1 += *p;
        s2 += s1;
    }
    printf("  read %" PRIu32 " bytes at %" PRIu32 " kHz: %" PRIu32 " ms, %" PRIu32 " kB/s, checksum %08" PRIx32 " %08" PRIx32 "\n",
           length, hz / HZ_PER_KHZ, us / US_PER_MS, us >= US_PER_MS ? length / (us / US_PER_MS) : 0, s1, s2);
}

/* See sdspeed.h. */
void sdspeed(uintptr_t dest, uint32_t size)
{
    struct sd_card card;
    struct fat_file file;
    uint32_t err = sd_init(0, &card), hz;

    if (!err)
        err = fat_open_bootbin(&file);
    if (err) {
        printf("!sdspeed: %04" PRIx32 "\n", err);
        return;
    }
    printf("sdspeed: %s, %s, BOOT.BIN in %" PRIu32 " runs\n", card.high_capacity ? "SDHC" : "SDSC",
           card.high_speed ? "high speed" : "default speed", file.runs);
    read_timed(&file, dest, size, card.hz);
    hz = sd_fall_back();
    if (hz)
        read_timed(&file, dest, size, hz);
}
