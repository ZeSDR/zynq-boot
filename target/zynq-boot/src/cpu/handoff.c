/*
 * handoff.c: the jump into the Linux kernel, with the on-chip RAM moved
 * high and DDR at 0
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
 * The kernel wants DDR from 0 (its zImage finds RAM's start by rounding its
 * own address down to 128 MiB) and is entered with the MMU and the data
 * cache off, r0 = 0, r1 = ~0 (no machine number: the DTB describes the
 * board) and r2 = the DTB. The loader runs from the low on-chip RAM, which
 * is exactly what the remap takes away, so the remap follows UG585 29.4.1
 * (DC-HW-ZYNQ-006): everything it needs is in registers first, no data is
 * read afterwards, and the instructions from the first store of the map on
 * are in one 32-byte cache line, fetched into the instruction cache with
 * that store before it runs. The map change itself:
 *   - slcr.OCM_CFG[RAM_HI] all ones: the four 64 KB sections high, at
 *     0xFFFC_0000 up (OCM3, with CPU 1's WFE loop at 0xFFFF_FE00, is
 *     already there and stays as it is);
 *   - the SCU's Filtering Start Address Register 0: the CPU sees DDR from
 *     0 (address filtering is on from reset, its end 0xFFE0_0000);
 *   - DMB, then the jump.
 * The SLCR is left unlocked; Linux locks and unlocks it itself.
 */

#include "cpu/handoff.h"

#include "xil_io.h"
#include "xparameters.h"

#define SLCR_UNLOCK        (XPS_SYS_CTRL_BASEADDR + 0x008u)
#define SLCR_OCM_CFG       (XPS_SYS_CTRL_BASEADDR + 0x910u)
#define SLCR_UNLOCK_KEY    0xDF0Du
#define OCM_CFG_RAM_HI     0xFu         /* All four sections high. */

/* mpcore Filtering_Start_Address_Register (UG585 B.24, 0xF8F0_0040). */
#define SCU_FILTER_START   (XPS_SCU_PERIPH_BASE + 0x40u)

/* The tail: r0 = the new OCM_CFG, r1 = SCU_FILTER_START's address, r2 =
   the DTB, r3 = the entry. Naked: no prologue, no stack, no literal pool
   (addresses come in registers). The first store and everything after it
   lie in one aligned cache line. */
#define REG __attribute__((unused))      /* Used in registers only. */

static void __attribute__((naked, noreturn, used)) handoff_tail(REG uint32_t ocm_cfg,
                                                                REG uint32_t filter,
                                                                REG uint32_t dtb,
                                                                REG uint32_t entry)
{
    __asm__ volatile(
        "   movw  r4, #(%c[ocm] & 0xffff)   \n"
        "   movt  r4, #((%c[ocm] >> 16) & 0xffff) \n"
        "   mov   r5, #0                    \n"
        "   dsb                             \n"
        "   isb                             \n"
        "   b     1f                        \n"
        "   .balign 32                      \n"
        "1: str   r0, [r4]                  \n"     /* OCM high. */
        "   str   r5, [r1]                  \n"     /* DDR from 0. */
        "   dmb                             \n"
        "   mov   r0, #0                    \n"
        "   mvn   r1, #0                    \n"
        "   bx    r3                        \n"
        :
        : [ocm] "i" (SLCR_OCM_CFG));
}

/* See handoff.h. */
void handoff(uint32_t dtb, uint32_t entry)
{
    void (*tail)(uint32_t, uint32_t, uint32_t, uint32_t) = handoff_tail;
    uint32_t ocm_cfg;

    Xil_Out32(SLCR_UNLOCK, SLCR_UNLOCK_KEY);
    ocm_cfg = Xil_In32(SLCR_OCM_CFG) | OCM_CFG_RAM_HI;
    tail(ocm_cfg, SCU_FILTER_START, dtb, entry);
    __builtin_unreachable();
}
