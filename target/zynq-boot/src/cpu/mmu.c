/*
 * mmu.c: a flat translation table, the MMU and the data cache on, and the
 * data cache's flush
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
 * With the MMU off every data access is strongly ordered: one at a time,
 * uncached, each waiting for the last. The MMU with a 1:1 map of 1 MiB
 * sections (ARMv7 short descriptors) gives each region the right type:
 *
 *   0x0000_0000  1 MiB   on-chip RAM: normal, write-through, so code and
 *                        data are cached and every write still reaches the
 *                        RAM, where JTAG reads the alive marker
 *   0x0010_0000  DDR up to BOARD_DDR_END (511 MiB on the E200, 1023 MiB
 *                        on the PlutoSky R2): normal, write-back,
 *                        write-allocate
 *   BOARD_DDR_END rest   PL, peripherals, high on-chip RAM: strongly
 *                        ordered as before, never executed (XN)
 *   0xFC00_0000  16 MiB  but the QSPI flash's linear window: normal,
 *                        cached, so a miss reads a whole line in one
 *                        burst; never executed (XN), never written (the
 *                        controller answers writes with an error)
 *
 * The L2 cache (PL310, 512 KB) comes up before the L1 data cache, as
 * UG585 3.9 orders it, with Xilinx's settings for the Zynq (their
 * standalone BSP's boot code); both caches prefetch. The core runs alone
 * (ACTLR.SMP 0), so nothing is marked shareable.
 */

#include "cpu/mmu.h"
#include "board.h"
#include "common/common.h"
#include "drivers/uart.h"

#include "xil_io.h"
#include "xparameters.h"
#include "xl2cc.h"
#include "xreg_cortexa9.h"

#define MIB              (1u << 20)
#define FLASH_START      0xFC000000u         /* The QSPI's linear window. */

/* Section descriptor bits (ARMv7-A short-descriptor format). */
#define SECTION          0x2u
#define B                (1u << 2)
#define C                (1u << 3)
#define XN               (1u << 4)
#define AP_FULL          (3u << 10)          /* Read/write at every level. */
#define TEX(n)           ((uint32_t)(n) << 12)

/* ACTLR (Cortex-A9 TRM r3p0, Arm DDI 0388G, 4.3.10): L1 data prefetch,
   and prefetch hints to the L2 cache; both off after reset. */
#define ACTLR_L1_PREFETCH (1u << 2)
#define ACTLR_L2_PREFETCH (1u << 1)

/* The L2 cache controller, as Xilinx's standalone BSP sets it up: data and
   instruction prefetch, early write response, parity, event bus, 8 ways of
   64 KB; the RAM latencies; and the SLCR's L2C_RAM, which UG585 3.4.10
   calls mandatory (an SLCR register without a name in its table). */
#define L2_AUX_CONTROL    0x72360000u
#define L2_TAG_LATENCY    0x0111u
#define L2_DATA_LATENCY   0x0121u
#define SLCR_UNLOCK       (XPS_SYS_CTRL_BASEADDR + 0x008u)
#define SLCR_LOCK         (XPS_SYS_CTRL_BASEADDR + 0x004u)
#define SLCR_L2C_RAM      (XPS_SYS_CTRL_BASEADDR + 0xA1Cu)
#define L2_ALL_WAYS       0xFFu

/* The L2's prefetch control (offset 0xF60; L2C-310 TRM r3p3, Arm DDI
   0246H, 3.3.14): double line fill (bit 30), instruction and data
   prefetch (bits 29, 28), and the prefetch offset (bits 4:0): the line
   fetched ahead is the current one + 1 + 7. */
#define L2_PREFETCH_CTRL_OFFSET 0xF60u
#define L2_PREFETCH_CTRL  0x70000007u

#define NORMAL_WB_WA     (TEX(1) | C | B)    /* Write-back, write-allocate. */
#define NORMAL_WT        (C)                 /* Write-through, no allocate. */
#define STRONGLY_ORDERED (XN)

/* 4096 sections of 1 MiB; the table must be 16 KB aligned (TTBR0). */
static uint32_t table[4096] __attribute__((aligned(16384)));

/* Cleans and invalidates (op 2, DCCISW) or invalidates (op 1, DCISW) the
   whole L1 data cache by set and way, its geometry from CCSIDR. */
static void dcache_by_set_way(int clean)
{
    uint32_t ccsidr, sets, ways, line_shift, way_shift, set, way;

    __arm_mcr(15, 2, 0, 0, 0, 0);                   /* CSSELR: L1 data. */
    CP15_ISB();
    ccsidr = __arm_mrc(15, 1, 0, 0, 0);
    line_shift = (ccsidr & 0x7) + 4;                /* log2 of the line bytes. */
    ways = ((ccsidr >> 3) & 0x3FF) + 1;
    sets = ((ccsidr >> 13) & 0x7FFF) + 1;
    way_shift = __builtin_clz(ways - 1);            /* Ways in the top bits. */
    for (way = 0; way < ways; way++)
        for (set = 0; set < sets; set++) {
            uint32_t operand = way << way_shift | set << line_shift;

            if (clean)
                __arm_mcr(15, 0, operand, 7, 14, 2);    /* DCCISW */
            else
                __arm_mcr(15, 0, operand, 7, 6, 2);     /* DCISW */
        }
    CP15_DSB();
}

/* Starts a maintenance operation on all ways of the L2 cache (invalidate,
   or clean and invalidate) and waits for it, then for the cache sync. */
static void l2_all_ways(uint32_t offset)
{
    Xil_Out32(XPS_L2CC_BASEADDR + offset, L2_ALL_WAYS);
    while (Xil_In32(XPS_L2CC_BASEADDR + offset) & L2_ALL_WAYS)
        ;
    Xil_Out32(XPS_L2CC_BASEADDR + XPS_L2CC_CACHE_SYNC_OFFSET, 0);
    while (Xil_In32(XPS_L2CC_BASEADDR + XPS_L2CC_CACHE_SYNC_OFFSET) & 1)
        ;
}

/* UG585 3.4.10's start-up sequence. */
static void l2_on(void)
{
    uint32_t base = XPS_L2CC_BASEADDR;

    Xil_Out32(base + XPS_L2CC_CNTRL_OFFSET, 0);
    Xil_Out32(base + XPS_L2CC_AUX_CNTRL_OFFSET, Xil_In32(base + XPS_L2CC_AUX_CNTRL_OFFSET) | L2_AUX_CONTROL);
    Xil_Out32(base + XPS_L2CC_TAG_RAM_CNTRL_OFFSET, L2_TAG_LATENCY);
    Xil_Out32(base + XPS_L2CC_DATA_RAM_CNTRL_OFFSET, L2_DATA_LATENCY);
    Xil_Out32(base + L2_PREFETCH_CTRL_OFFSET, L2_PREFETCH_CTRL);
    l2_all_ways(XPS_L2CC_CACHE_INVLD_WAY_OFFSET);
    Xil_Out32(base + XPS_L2CC_IAR_OFFSET, Xil_In32(base + XPS_L2CC_ISR_OFFSET));
    Xil_Out32(SLCR_UNLOCK, 0xDF0D);
    Xil_Out32(SLCR_L2C_RAM, 0x00020202);
    Xil_Out32(SLCR_LOCK, 0x767B);
    Xil_Out32(base + XPS_L2CC_CNTRL_OFFSET, XPS_L2CC_ENABLE_MASK);
}

void dcache_flush(void)
{
    dcache_by_set_way(1);                           /* L1 into L2, */
    if (Xil_In32(XPS_L2CC_BASEADDR + XPS_L2CC_CNTRL_OFFSET) & XPS_L2CC_ENABLE_MASK)
        l2_all_ways(XPS_L2CC_CACHE_INV_CLN_WAY_OFFSET);     /* then into DDR. */
}

void mmu_on(void)
{
    uint32_t i, sctlr;

    for (i = 0; i < 4096; i++) {
        uint32_t base = i * MIB;
        uint32_t type = base == 0 ? NORMAL_WT : base < BOARD_DDR_END ? NORMAL_WB_WA
                      : base - FLASH_START < BOARD_FLASH_SIZE ? NORMAL_WB_WA | XN : STRONGLY_ORDERED;

        table[i] = base | type | AP_FULL | SECTION;
    }
    dcache_by_set_way(0);                           /* No stale lines. */
    __arm_mcr(15, 0, 0, 8, 7, 0);                   /* TLBIALL */
    __arm_mcr(15, 0, 0, 2, 0, 2);                   /* TTBCR: TTBR0 only. */
    __arm_mcr(15, 0, (uint32_t)table, 2, 0, 0);     /* TTBR0, walks uncached. */
    __arm_mcr(15, 0, 0x1, 3, 0, 0);                 /* DACR: domain 0 client. */
    __arm_mcr(15, 0, __arm_mrc(15, 0, 1, 0, 1) | ACTLR_L1_PREFETCH | ACTLR_L2_PREFETCH, 1, 0, 1);
    CP15_DSB();
    CP15_ISB();
    l2_on();
    sctlr = __arm_mrc(15, 0, 1, 0, 0);
    sctlr |= XREG_CP15_CONTROL_M_BIT | XREG_CP15_CONTROL_C_BIT;
    __arm_mcr(15, 0, sctlr, 1, 0, 0);
    CP15_ISB();
    __arm_mcr(15, 0, 0, 7, 5, 6);                   /* BPIALL */
    CP15_ISB();
    printf("MMU on; L1 caches on, ACTLR %08" PRIx32 "; L2 control %08" PRIx32 ", aux %08" PRIx32
           ", prefetch %08" PRIx32 "\n", __arm_mrc(15, 0, 1, 0, 1),
           Xil_In32(XPS_L2CC_BASEADDR + XPS_L2CC_CNTRL_OFFSET),
           Xil_In32(XPS_L2CC_BASEADDR + XPS_L2CC_AUX_CNTRL_OFFSET),
           Xil_In32(XPS_L2CC_BASEADDR + L2_PREFETCH_CTRL_OFFSET));
}
