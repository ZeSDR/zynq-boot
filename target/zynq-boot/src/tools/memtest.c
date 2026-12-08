/*
 * memtest.c: a DDR memory test over every word the CPU sees, with progress
 * on the console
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
 * Two passes: every word is first written with its own address, then all
 * are read back; the second pass does the same with the address inverted.
 * Writing the whole range before reading finds address lines that are
 * stuck or shorted (two addresses on one word), the inverted pass every
 * data bit in both states. With the data cache on, it is written back and
 * emptied between writing and reading, so every word is read from DDR.
 * The accesses are plain, not volatile, so the compiler may merge and
 * vectorise them; the flush between the passes is an external call, which
 * it must assume touches memory, so nothing is reordered across it.
 *
 * One dot per block while writing, one line per block while reading back;
 * the first wrong word ends the test, its address is left in the alive
 * marker.
 */

#include "tools/memtest.h"
#include "cpu/mmu.h"
#include "cpu/start.h"
#include "drivers/uart.h"

/* Writes every word from start to end (exclusive) with its own address,
   XORed with invert (0, or all ones for the inverted pass). */
static void write_block(uint32_t start, uint32_t end, uint32_t invert)
{
    uint32_t address;

    for (address = start; address < end; address += 4)
        *(uint32_t *)address = address ^ invert;
}

/* Reads them back; at the first wrong word prints it, records its
   address in the alive marker and returns -1, else 0. */
static int check_block(uint32_t start, uint32_t end, uint32_t invert)
{
    uint32_t address, value;

    for (address = start; address < end; address += 4) {
        value = *(uint32_t *)address;
        if (value != (address ^ invert)) {
            boot_alive.detail = address;
            printf(" FAILED at %08" PRIx32 ": read %08" PRIx32 ", expected %08" PRIx32 "\n",
                   address, value, address ^ invert);
            return -1;
        }
    }
    return 0;
}

/* The next block boundary after address, at most end. */
static uint32_t block_end(uint32_t address, uint32_t end, uint32_t block)
{
    uint32_t next = (address | (block - 1)) + 1;

    return next < end ? next : end;
}

/* Tests every word from start to end (exclusive) in both passes, with
   progress per block (a power of two); 0 if all were right, else -1. */
int memtest(uint32_t start, uint32_t end, uint32_t block)
{
    static const uint32_t patterns[] = { 0x00000000u, 0xFFFFFFFFu };
    static const char *const names[] = { "address", "inverted address" };
    uint32_t a, b;
    unsigned pass;

    printf("memtest %08" PRIx32 "-%08" PRIx32 ", %" PRIu32 " MiB blocks\n", start, end - 1, block >> 20);
    for (pass = 0; pass < sizeof patterns / sizeof patterns[0]; pass++) {
        printf("pass %u, %s: write ", pass + 1, names[pass]);
        for (a = start; a < end; a = b) {
            b = block_end(a, end, block);
            write_block(a, b, patterns[pass]);
            printf(".");
        }
        printf("\n");
        dcache_flush();             /* Read back from DDR, not the cache. */
        for (a = start; a < end; a = b) {
            b = block_end(a, end, block);
            printf("pass %u check %08" PRIx32, pass + 1, a);
            if (check_block(a, b, patterns[pass]))
                return -1;
            printf(" ok\n");
        }
    }
    printf("memtest pass\n");
    return 0;
}
