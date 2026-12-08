/*
 * pcap.c: the DevC DMA: the bitstream into the PL through the PCAP, and
 * linux.img into DDR in loopback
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
 * Every container moves by this DMA, never by CPU copies, so that
 * decryption through the AES engine takes the same path later
 * (DC-ARCH-BOOT-008). The sequence is that of Xilinx's FSBL (embeddedsw
 * lib/sw_apps/zynq_fsbl/src/drivers/pcap.c: FabricInit, PcapLoadPartition,
 * PcapDataTransfer) and UG585 6.4.6 (DC-HW-ZYNQ-005):
 *   - every transaction 64-byte aligned; addresses and lengths come from
 *     bootgen's partition headers, which image.c checked;
 *   - the four DMA registers written in order: source, destination,
 *     source length, destination length (in words);
 *   - the two lowest address bits 01 mark the last command, which then
 *     raises INT_STS[DMA_DONE];
 *   - to the PL: destination 0xFFFF_FFFF, loopback off, after PROG_B;
 *   - to memory: MCTRL[INT_PCAP_LPBK] on, cleared again afterwards.
 * The source is the QSPI's linear window, read by the DMA directly, or,
 * booted from a card, the bitstream's staging buffer in DDR, sent while
 * the card is read on (DC-ARCH-BOOT-008). zynq-boot's data cache is off
 * on this path, so the DMA's writes need no cache maintenance.
 */

#include "drivers/pcap.h"
#include "common/common.h"
#include "cpu/start.h"
#include "drivers/qspi.h"

#include "xil_io.h"
#include "xparameters.h"
#include "xdevcfg_hw.h"

#define DEVCFG             XPS_DEV_CFG_APB_BASEADDR
#define LAST_TRANSFER      0x1u         /* Address bits 1:0 = 01. */
#define DMA_TO_PCAP        XDCFG_DMA_INVALID_ADDRESS

/* MCTRL[PCFG_POR_B] (UG585 B.16): the PL has power and its power-on
   reset is over. Not in xdevcfg_hw.h (the FSBL's pcap.h defines it). */
#define MCTRL_PCFG_POR_B   (1u << 8)

/* The SLCR's level shifters (UG585 B.28, LVL_SHFTR_EN): 0xA enables the
   signals from the PS to the PL, as needed for configuration; 0xF, all,
   is set later by ps7_post_config. */
#define SLCR_UNLOCK        (XPS_SYS_CTRL_BASEADDR + 0x008u)
#define SLCR_LVL_SHFTR_EN  (XPS_SYS_CTRL_BASEADDR + 0x900u)
#define SLCR_UNLOCK_KEY    0xDF0Du
#define LVL_PS_TO_PL       0xAu

/* Timeouts, in ms of the global timer (half the CPU clock, about
   333 MHz; its low 32 bits wrap after 12 s). */
#define INIT_TIMEOUT_MS    30u
#define DMA_TIMEOUT_MS     5000u

/* After a power-on the PL's own power-on reset may still run when the
   loader gets to the bitstream: the PS is up first and the loader is
   quick. It is waited for; a PL that stays in reset this long has no
   power. */
#define POWER_TIMEOUT_MS   1000u

uint32_t pcap_power_wait;               /* See pcap.h. */

static uint32_t reg(uint32_t offset)
{
    return Xil_In32(DEVCFG + offset);
}

static void set_reg(uint32_t offset, uint32_t value)
{
    Xil_Out32(DEVCFG + offset, value);
}

/* Waits until every bit of mask is set in INT_STS, an error bit is set or
   timeout ms pass; PCAP_DMA_ERROR (the error bits in the marker's
   detail), PCAP_TIMEOUT, or 0. */
static uint32_t wait_status(uint32_t mask, uint32_t timeout)
{
    uint32_t start = timer_now(), status;

    timeout = timer_ticks(timeout);

    for (;;) {
        status = reg(XDCFG_INT_STS_OFFSET);
        if (status & XDCFG_IXR_ERROR_FLAGS_MASK) {
            boot_alive.detail = status & XDCFG_IXR_ERROR_FLAGS_MASK;
            return PCAP_DMA_ERROR;
        }
        if ((status & mask) == mask)
            return PCAP_OK;
        if (timer_now() - start > timeout)
            return PCAP_TIMEOUT;
    }
}

/* Waits until MCTRL[PCFG_POR_B] is set, the wait's ticks into
   pcap_power_wait; non-zero on timeout. */
static int wait_power(void)
{
    uint32_t start = timer_now();

    while ((reg(XDCFG_MCTRL_OFFSET) & MCTRL_PCFG_POR_B) == 0)
        if ((timer_now() - start) > timer_ticks(POWER_TIMEOUT_MS))
            return 1;
    pcap_power_wait = timer_now() - start;
    return 0;
}

/* Waits until STATUS[PCFG_INIT] reads level; non-zero on timeout. */
static int wait_init(uint32_t level)
{
    uint32_t start = timer_now();

    while ((reg(XDCFG_STATUS_OFFSET) & XDCFG_STATUS_PCFG_INIT_MASK) != level)
        if (timer_now() - start > timer_ticks(INIT_TIMEOUT_MS))
            return 1;
    return 0;
}

/* One DMA transfer of length bytes started, the last of its set. INT_STS
   is cleared first, so old flags cannot count. */
static void dma_start(uint32_t source, uint32_t dest, uint32_t length)
{
    uint32_t words = length / 4;

    set_reg(XDCFG_INT_STS_OFFSET, XDCFG_IXR_ALL_MASK);
    set_reg(XDCFG_DMA_SRC_ADDR_OFFSET, source | LAST_TRANSFER);
    set_reg(XDCFG_DMA_DEST_ADDR_OFFSET, dest | LAST_TRANSFER);
    set_reg(XDCFG_DMA_SRC_LEN_OFFSET, words);
    set_reg(XDCFG_DMA_DEST_LEN_OFFSET, words);
}

/* One DMA transfer, then DMA done awaited. */
static uint32_t dma(uint32_t source, uint32_t dest, uint32_t length)
{
    dma_start(source, dest, length);
    return wait_status(XDCFG_IXR_DMA_DONE_MASK, DMA_TIMEOUT_MS);
}

/* devcfg unlocked (its first access after reset wants the key) and the
   PCAP chosen over the ICAP; send-on-every-cycle rate off (it is for
   encrypted data, UG585 6.4.6). */
static void pcap_setup(void)
{
    set_reg(XDCFG_UNLOCK_OFFSET, XDCFG_UNLOCK_DATA);
    set_reg(XDCFG_CTRL_OFFSET, (reg(XDCFG_CTRL_OFFSET) & ~XDCFG_CTRL_PCAP_RATE_EN_MASK)
                               | XDCFG_CTRL_PCAP_PR_MASK | XDCFG_CTRL_PCAP_MODE_MASK);
}

/* See pcap.h. */
uint32_t pcap_bitstream_start(uintptr_t source, uint32_t length)
{
    uint32_t ctrl;

    pcap_setup();
    if (wait_power())
        return PCAP_NO_PL_POWER;
    Xil_Out32(SLCR_UNLOCK, SLCR_UNLOCK_KEY);
    Xil_Out32(SLCR_LVL_SHFTR_EN, LVL_PS_TO_PL);
    set_reg(XDCFG_MCTRL_OFFSET, reg(XDCFG_MCTRL_OFFSET) & ~XDCFG_MCTRL_PCAP_LPBK_MASK);

    /* PROG_B pulsed: the PL clears its configuration (INIT low), then
       waits for the new one (INIT high). */
    ctrl = reg(XDCFG_CTRL_OFFSET);
    set_reg(XDCFG_CTRL_OFFSET, ctrl | XDCFG_CTRL_PCFG_PROG_B_MASK);
    set_reg(XDCFG_CTRL_OFFSET, ctrl & ~XDCFG_CTRL_PCFG_PROG_B_MASK);
    if (wait_init(0))
        return PCAP_NO_INIT;
    set_reg(XDCFG_CTRL_OFFSET, ctrl | XDCFG_CTRL_PCFG_PROG_B_MASK);
    if (wait_init(XDCFG_STATUS_PCFG_INIT_MASK))
        return PCAP_NO_INIT;

    dma_start((uint32_t)source, DMA_TO_PCAP, length);
    return PCAP_OK;
}

/* See pcap.h. */
uint32_t pcap_bitstream_done(void)
{
    uint32_t err = wait_status(XDCFG_IXR_DMA_DONE_MASK, DMA_TIMEOUT_MS);

    if (err)
        return err;
    return wait_status(XDCFG_IXR_PCFG_DONE_MASK, DMA_TIMEOUT_MS) == PCAP_OK ? PCAP_OK
                                                                         : PCAP_NO_DONE;
}

/* See pcap.h. */
uint32_t pcap_load_bitstream(uint32_t flash_offset, uint32_t length)
{
    uint32_t err = pcap_bitstream_start(QSPI_WINDOW + flash_offset, length);

    return err ? err : pcap_bitstream_done();
}

/* See pcap.h. */
uint32_t pcap_copy(uint32_t flash_offset, uint32_t dest, uint32_t length)
{
    uint32_t err;

    pcap_setup();
    set_reg(XDCFG_MCTRL_OFFSET, reg(XDCFG_MCTRL_OFFSET) | XDCFG_MCTRL_PCAP_LPBK_MASK);
    err = dma(QSPI_WINDOW + flash_offset, dest, length);
    set_reg(XDCFG_MCTRL_OFFSET, reg(XDCFG_MCTRL_OFFSET) & ~XDCFG_MCTRL_PCAP_LPBK_MASK);
    return err;
}
