/*
 * start.c: the first C code: the alive marker, the instruction cache, .data
 * and .bss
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
 * Reached from the reset vector with the stack pointer at __stack_top
 * (vectors.c). The BootROM leaves the MMU and the caches off and the CPU in
 * supervisor mode (UG585 6.3.12), and has copied the image to 0. Left to
 * do: .data from its initial values in the image (__data_load) to where it
 * runs (__data_start to __data_end), and .bss (__bss_start to __bss_end)
 * cleared; boot.ld aligns all of them to words. The loops are plain C: no C
 * library, and -fno-tree-loop-distribute-patterns keeps GCC from turning
 * them into memcpy and memset calls (the link would fail: -nostdlib).
 *
 * Coprocessor 15 is reached with GCC's ACLE intrinsics (arm_acle.h), which
 * the compiler turns into single mcr/mrc instructions.
 */

#include <arm_acle.h>

#include "cpu/start.h"
#include "drivers/led.h"
#include "common/common.h"
#include "boot/main.h"

#include "xreg_cortexa9.h"

__attribute__((section(".alive")))
volatile struct boot_alive boot_alive;

/* Word copy, both ends word aligned. */
static void memcpy32(uint32_t *dst, const uint32_t *src, const uint32_t *dst_end)
{
    while (dst < dst_end)
        *dst++ = *src++;
}

/* Word clear, both ends word aligned. */
static void memclr32(uint32_t *dst, const uint32_t *dst_end)
{
    while (dst < dst_end)
        *dst++ = 0;
}

/*
 * Instruction cache and branch prediction on, vectors low at VBAR = 0. The
 * data cache stays off with the MMU: data accesses are then strongly
 * ordered, until mmu_on (mmu.c) turns the data cache on for DDR.
 */
static void cache_on(void)
{
    uint32_t sctlr;

    __arm_mcr(15, 0, 0, 7, 5, 0);           /* ICIALLU: invalidate I-cache. */
    __arm_mcr(15, 0, 0, 7, 5, 6);           /* BPIALL: branch predictor. */
    __arm_mcr(15, 0, 0, 12, 0, 0);          /* VBAR: vectors at 0. */
    CP15_DSB();
    sctlr = __arm_mrc(15, 0, 1, 0, 0);      /* SCTLR */
    sctlr &= ~XREG_CP15_CONTROL_V_BIT;
    sctlr |= XREG_CP15_CONTROL_I_BIT | XREG_CP15_CONTROL_Z_BIT;
    __arm_mcr(15, 0, sctlr, 1, 0, 0);
    CP15_ISB();
}

/* See start.h. The step is the marker's word while it holds one, else
   the step an earlier error kept (a fault while failing). */
uint32_t post_error(uint32_t code)
{
    uint32_t now = boot_alive.post;
    uint32_t step = (POST_CLASS(now) == POST_STEP && (now >> 16) == 0) ? now : (now >> 16);

    return (step << 16) | code;
}

/* The end of every path: records the final POST code in the alive marker and
   spins in on-chip RAM, leaving the flash and the debug port free. */
void boot_idle(uint32_t post)
{
    if (POST_CLASS(post) == POST_STEP) {
        boot_alive.post = post;
        for (;;)
            ;
    }
    boot_alive.post = post_error(post);
    led_blink_forever(post);        /* An error: its class and code on the LED. */
}

/* The first C function, entered from reset_entry (vectors.c) with the
   main stack set: marker, instruction cache, .data, .bss, then main. */
void boot_start(void)
{
    /* First of all, before clocks or console: the alive marker. */
    boot_alive.table = 0;
    boot_alive.row = 0;
    boot_alive.detail = 0;
    boot_alive.post = POST_START;

    cache_on();
    memcpy32(__data_start, __data_load, __data_end);
    memclr32(__bss_start, __bss_end);
    boot_main();
}
