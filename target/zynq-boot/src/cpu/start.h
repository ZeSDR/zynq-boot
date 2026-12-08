/*
 * start.h: exports of start.c: the alive marker, the first C code and the
 * idle loop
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

#ifndef __ZYNQ_BOOT_CPU_START_H__
#define __ZYNQ_BOOT_CPU_START_H__

#include "common/common.h"
#include "common/post.h"

/*
 * The alive marker: 16 bytes at a fixed address, 0x0002_FFF0, the last of
 * the low on-chip RAM (boot.ld, symbol boot_alive), read over JTAG
 * without knowing the image. Its first word is a POST code, like the
 * codes a PC's BIOS writes during its power-on self-test: one value per
 * step of the boot, so the last one written shows how far the loader
 * got. A reset clears on-chip RAM, so any code
 * but 0 was written since. table and row say which step of ps7_init runs
 * (a hanging poll shows there).
 *
 * The codes are namespaced (post.h, DC-ARCH-BOOT-015): a step is class 0;
 * an error is its module's class and code in bits 15:0, and the step the
 * boot had reached in bits 31:16, so the word says both where and why.
 */
struct boot_alive {
    uint32_t post;          /* A step, or step << 16 | error. */
    uint32_t table;         /* ps7_init table being run (PS7_TABLE_...). */
    uint32_t row;           /* Its row. */
    uint32_t detail;        /* Fault: the exception's lr; memory test: the
                               failing address; image and PCAP errors:
                               where or why (start.h's POST codes); from
                               POST_PL on without an error: the us waited
                               for the PL's power-on reset. */
} PACKED32;                 /* Word accesses: JTAG reads whole words. */

/* The boot's steps (class 0), in the order it passes them; booted from
   a card, POST_SD_READY and POST_BOOTBIN come before POST_IMAGE_FOUND. */
enum boot_step {
    POST_START       = POST_CODE(POST_STEP, 0x01),  /* C code runs. */
    POST_CLOCKS      = POST_CODE(POST_STEP, 0x02),  /* MIO, PLLs and clocks set. */
    POST_DDR         = POST_CODE(POST_STEP, 0x03),  /* DDR controller initialised. */
    POST_CONSOLE     = POST_CODE(POST_STEP, 0x04),  /* Peripherals set: the console. */
    POST_MEMTEST_RUN = POST_CODE(POST_STEP, 0x05),  /* Memory test running. */
    POST_DONE        = POST_CODE(POST_STEP, 0x06),  /* Done; idle (no partition table). */
    POST_IMAGE_FOUND = POST_CODE(POST_STEP, 0x07),  /* A full image's tables found. */
    POST_PL          = POST_CODE(POST_STEP, 0x08),  /* Bitstream in, ps7_post_config run. */
    POST_LINUX       = POST_CODE(POST_STEP, 0x09),  /* linux.img in DDR. */
    POST_HANDOFF     = POST_CODE(POST_STEP, 0x0A),  /* Watchdog armed; into the kernel. */
    POST_SD_READY    = POST_CODE(POST_STEP, 0x0B),  /* Booted from a card: the card ready. */
    POST_BOOTBIN     = POST_CODE(POST_STEP, 0x0C),  /* BOOT.BIN found on the card. */
};

/* The loader's own errors, ps7_init's and the memory test's; each other
   module's are in its header (post.h lists the classes). */
enum boot_error {
    POST_SILICON     = POST_CODE(POST_BOOT, 0x01),      /* PS version the tables are not for. */
    POST_POLL        = POST_CODE(POST_PS7, 0x01),       /* A poll timed out at table, row. */
    POST_MEMTEST_BAD = POST_CODE(POST_MEMTEST, 0x01),   /* Failed at detail. */
};

extern volatile struct boot_alive boot_alive;

/* The first C function, from reset_entry (vectors.c): marker, caches,
   .data, .bss, then boot_main. */
void boot_start(void) __attribute__((noreturn));

/* An error code with the step reached so far in bits 31:16, as the
   marker holds it. */
uint32_t post_error(uint32_t code);

/* The end of every path: the final POST code into the marker (an error
   with its step), then a spin in on-chip RAM; for an error its class and
   code blinked on the LED instead (led.h). */
void boot_idle(uint32_t post) __attribute__((noreturn));

#endif /* __ZYNQ_BOOT_CPU_START_H__ */
