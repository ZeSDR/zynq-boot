/*
 * qspi.c: the QSPI controller's linear window: clock and read command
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
 * qspi_setup sets the QSPI controller for linear reads, whole, and the
 * flash's clock and linear read command from the board description
 * (board.h): the reference divisor, the controller's
 * divider, the loopback clock (LPBK_DLY_ADJ, used only at the divider's
 * 2; the BootROM leaves it on) and LQSPI_CFG. ps7_init's own clock is not
 * the board's. A board above its controller's specified clock names a safe
 * one too (BOARD_QSPI_SAFE_BAUD_CODE): taken after a boot that did not
 * finish, and when a transfer at the fast one fails (DC-ARCH-BOOT-018).
 */

#include "drivers/qspi.h"
#include "board.h"
#include "common/common.h"
#include "cpu/mmu.h"

#include "xil_io.h"
#include "xparameters.h"
#include "xqspips_hw.h"

/* SLCR_LOCK and SLCR_UNLOCK are offsets, from xqspips_hw.h. */
#define SLCR_LQSPI_CLK    (XPS_SYS_CTRL_BASEADDR + 0x14Cu)   /* LQSPI_CLK_CTRL */
#define LQSPI_CLK(div)    ((uint32_t)(div) << 8 | 1u)        /* IO PLL, active. */

/* The controller's baud rate divider, Config_reg[5:3]: 2 << code. */
#define BAUD_SHIFT        3

/* Config_reg for linear reads, as the BootROM leaves it after a QSPI boot
   (0x800A38C1 read on the AntSDR E200 at baud code 0): linear mode
   (IFMODE), HOLD_B driven, 32-bit FIFO words, master; the peripheral chip
   select (PCS, bit 10) 0, as linear mode needs; the reserved bits 17 and
   13:11 set as the BootROM sets them. Set whole, so that a loader started
   over JTAG, after a BootROM that never set the controller up, reads the
   flash too (DC-ARCH-BOOT-020). */
#define QSPI_CR_RESERVED  0x00023800u    /* bits 17 and 13:11 */
#define QSPI_CR_LINEAR    (XQSPIPS_CR_IFMODE_MASK | XQSPIPS_CR_HOLD_B_MASK | QSPI_CR_RESERVED \
                           | XQSPIPS_CR_DATA_SZ_MASK | XQSPIPS_CR_MSTREN_MASK)

/* Sets the controller for linear reads, the reference divisor, its divider,
   the loopback clock and the linear read command together, with the
   controller off and nothing in flight; stale lines of the window are
   dropped from the caches. */
static void qspi_linear(uint32_t ref_divisor, uint32_t baud_code, uint32_t lpbk,
                        uint32_t lqspi_cfg)
{
    uint32_t base = XPS_QSPI_BASEADDR;

    CP15_DSB();                                     /* No read in flight. */
    Xil_Out32(base + XQSPIPS_ER_OFFSET, 0);         /* Controller off. */
    Xil_Out32(XPS_SYS_CTRL_BASEADDR + SLCR_UNLOCK, 0xDF0D);
    Xil_Out32(SLCR_LQSPI_CLK, LQSPI_CLK(ref_divisor));
    Xil_Out32(XPS_SYS_CTRL_BASEADDR + SLCR_LOCK, 0x767B);
    Xil_Out32(base + XQSPIPS_CR_OFFSET, QSPI_CR_LINEAR | baud_code << BAUD_SHIFT);
    Xil_Out32(base + XQSPIPS_LPBK_DLY_ADJ_OFFSET, lpbk);
    Xil_Out32(base + XQSPIPS_LQSPI_CR_OFFSET, lqspi_cfg);
    Xil_Out32(base + XQSPIPS_ER_OFFSET, XQSPIPS_ER_ENABLE_MASK);
    dcache_flush();                                 /* No stale lines of it. */
}

static int qspi_safe;

/* See qspi.h. */
void qspi_setup(int safe)
{
    qspi_safe = safe || BOARD_QSPI_BAUD_CODE == BOARD_QSPI_SAFE_BAUD_CODE;
    qspi_linear(BOARD_QSPI_REF_DIVISOR,
                qspi_safe ? BOARD_QSPI_SAFE_BAUD_CODE : BOARD_QSPI_BAUD_CODE,
                BOARD_QSPI_LPBK_DLY_ADJ, BOARD_LQSPI_CFG);
}

/* See qspi.h. */
int qspi_fall_back(void)
{
    if (qspi_safe)
        return 0;
    qspi_setup(1);
    return 1;
}
