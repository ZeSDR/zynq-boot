/*
 * memspeed.c: how fast the CPU writes and reads DDR and reads the flash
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
 * Times word writes and word reads over a block with the global timer,
 * which counts at half the CPU clock. The block is far larger than the
 * caches, so the numbers are DDR's, not the cache's; with the data cache
 * on it is written back and emptied before each read, and the time of
 * that is part of the write. MB/s are 10^6 bytes per second.
 */

#include "tools/memspeed.h"
#include "common/common.h"
#include "cpu/mmu.h"
#include "drivers/uart.h"

#include "xil_io.h"
#include "xparameters.h"

static void report(const char *what, uint32_t size, uint32_t ticks)
{
    uint32_t us = timer_us(ticks);

    printf("  %s %" PRIu32 " MiB: %" PRIu32 " ms, %" PRIu32 " MB/s\n",
           what, size >> 20, us / 1000, us ? size / us : 0);
}

void memspeed(const char *label, uint32_t start, uint32_t size)
{
    uint32_t *p, *end = (uint32_t *)(start + size);
    uint32_t t, sum = 0;

    printf("memspeed, %s:\n", label);

    t = timer_now();
    for (p = (uint32_t *)start; p < end; p++)
        *p = (uint32_t)p;
    dcache_flush();
    report("write", size, timer_now() - t);

    t = timer_now();
    for (p = (uint32_t *)start; p < end; p++)
        sum += *p;
    report("read ", size, timer_now() - t);

    /* The sum keeps the read loop from being optimised away. */
    if (sum == 0x12345678u)
        printf("  (sum %08" PRIx32 ")\n", sum);
}

/*
 * The QSPI flash through the controller's linear window (0xFC00_0000, the
 * first 16 MiB, one flash in 3-byte addressing): size bytes from offset,
 * read word by word; with the cache on, each miss is one burst of a line.
 * The controller's settings are printed first; a Fletcher-style checksum
 * (s1 the sum of the words, s2 the sum of the s1) lets the host compare
 * what was read with the flash's contents. Not from offset 0: with dummy
 * cycles (EBh, 6Bh, 0Bh) a read that starts at the flash's address 0
 * returns all ones (DC-HW-E200-003).
 */
void flashspeed(const char *label, uint32_t offset, uint32_t size)
{
    const uint32_t *p = (const uint32_t *)(XPS_QSPI_LINEAR_BASEADDR + offset);
    const uint32_t *end = (const uint32_t *)(XPS_QSPI_LINEAR_BASEADDR + offset + size);
    uint32_t t, us, s1 = 0, s2 = 0;

    printf("flashspeed, %s: LQSPI_CLK_CTRL %08" PRIx32 ", Config %08" PRIx32 ", LQSPI_CFG %08" PRIx32 "\n",
           label, Xil_In32(XPS_SYS_CTRL_BASEADDR + 0x14C), Xil_In32(XPS_QSPI_BASEADDR + 0x00),
           Xil_In32(XPS_QSPI_BASEADDR + 0xA0));

    t = timer_now();
    while (p < end) {
        s1 += *p++;
        s2 += s1;
    }
    us = timer_us(timer_now() - t);
    printf("  read %08" PRIx32 "-%08" PRIx32 ": %" PRIu32 " ms, %" PRIu32 " kB/s, checksum %08" PRIx32 " %08" PRIx32 "\n",
           offset, offset + size - 1, us / 1000, us >= 1000 ? size / (us / 1000) : 0, s1, s2);
}
