/*
 * sd.c: the SD controller, the card and its reads by ADMA2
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
 * SD0, an SD 2.0 host controller (UG585 13, B.27), and the card behind it
 * (DC-ARCH-BOOT-021, -022, DC-HW-ZYNQ-010):
 *   - the controller reset whole, the card told present by the card-detect
 *     test bits, 3.3 V, ADMA2 with 32-bit descriptors;
 *   - the card taken over as the BootROM leaves it (deselected, a new RCA,
 *     its CSD, selected), or initialised in full when any step of that
 *     fails;
 *   - 4 bits, then high speed by CMD6 where the card offers it, at most
 *     SD_HS_HZ, else SD_DS_HZ; SD_DS_HZ from the start with safe;
 *   - reads by CMD18 with auto CMD12, each through a descriptor table that
 *     scatters the blocks into the destination and the discard buffer; a
 *     read that fails is stopped by CMD12, so that the card is back in its
 *     transfer state for the next.
 * The card's state is this module's own.
 * Every wait is bounded by the global timer. The data cache is off where
 * the card is read, so the DMA's writes need no cache maintenance.
 */

#include "drivers/sd.h"
#include "common/common.h"
#include "cpu/start.h"
#include "drivers/ps7.h"

#include "xil_io.h"
#include "xparameters.h"
#include "xsdps_hw.h"

/* The trace of a card's bring-up (make SD_DEBUG=1). */
#if defined(BOOT_SD_DEBUG)
#include "drivers/uart.h"
#define SD_TRACE(...)  printf(__VA_ARGS__)
#else
#define SD_TRACE(...)  ((void)0)
#endif

#define SD_BASE              XPS_SDIO0_BASEADDR

/* The clocks (DC-ARCH-BOOT-022): identification, default speed, high
   speed. */
#define SD_INIT_HZ           400000u
#define SD_DS_HZ             25000000u
#define SD_HS_HZ             50000000u

/* The SDIO reference's source (SLCR, UG585 B.28): the PLLs' multipliers
   and the dividers of the CPU's clock and of SDIO_CLK_CTRL, from which
   the reference's frequency follows; the CPU's clock is ps7_init's. */
#define SLCR_ARM_PLL_CTRL    (XPS_SYS_CTRL_BASEADDR + 0x100u)
#define SLCR_DDR_PLL_CTRL    (XPS_SYS_CTRL_BASEADDR + 0x104u)
#define SLCR_IO_PLL_CTRL     (XPS_SYS_CTRL_BASEADDR + 0x108u)
#define SLCR_ARM_CLK_CTRL    (XPS_SYS_CTRL_BASEADDR + 0x120u)
#define SLCR_SDIO_CLK_CTRL   (XPS_SYS_CTRL_BASEADDR + 0x150u)
#define PLL_FDIV(ctrl)       (((ctrl) >> 12) & 0x7Fu)
#define PLL_BYPASS_FORCE     (1u << 4)
#define CLK_SRCSEL(ctrl)     (((ctrl) >> 4) & 3u)
#define CLK_DIVISOR(ctrl)    (((ctrl) >> 8) & 0x3Fu)

/* The controller's SD clock divider: base / 2N, N a power of two up to
   128, 0 for the base clock itself. */
#define SD_DIV_MAX           256u

/* The responses, as the command register selects them: xsdps_hw.h's
   RESP_NONE to RESP_R3; R6 (the RCA) and R7 (CMD8's echo) as R1, with no
   busy behind them. */
#define SD_RESP_R6  (RESP_R1)
#define SD_RESP_R7  (RESP_R1)

/* The commands as the command register takes them: the index from
   xsdps_hw.h (an application command's without its prefix), the
   response, data present. */
#define SD_CMD_DESELECT      (CMD7 | RESP_NONE)
#define SD_CMD_SELECT        (CMD7 | RESP_R1B)
#define SD_CMD_GO_IDLE       (CMD0 | RESP_NONE)
#define SD_CMD_IF_COND       (CMD8 | SD_RESP_R7)
#define SD_CMD_APP           (CMD55 | RESP_R1)
#define SD_CMD_OP_COND       ((ACMD41 & XSDPS_CMD_MASK) | RESP_R3)
#define SD_CMD_ALL_CID       (CMD2 | RESP_R2)
#define SD_CMD_RCA           (CMD3 | SD_RESP_R6)
#define SD_CMD_CSD           (CMD9 | RESP_R2)
#define SD_CMD_BLOCKLEN      (CMD16 | RESP_R1)
#define SD_CMD_BUS_WIDTH     ((ACMD6 & XSDPS_CMD_MASK) | RESP_R1)
#define SD_CMD_SWITCH        (CMD6 | RESP_R1 | XSDPS_DAT_PRESENT_SEL_MASK)
#define SD_CMD_READ_MULTI    (CMD18 | RESP_R1 | XSDPS_DAT_PRESENT_SEL_MASK)
#define SD_CMD_STOP          (CMD12 | RESP_R1B | XSDPS_CMD_TYPE_ABORT_MASK)
#define SD_CMD_INDEX(cmd)    (((cmd) & XSDPS_CMD_MASK) >> 8)

/* The arguments and replies (SD Physical Layer Simplified Specification
   4.3, 4.9): CMD8's voltage and check pattern; ACMD41's capacity support,
   voltage window and ready bit; ACMD6's 4 bits; CMD6's switch of function
   group 1 to high speed, its 64-byte status and the group's result in
   byte 16; an RCA in a word's top half. */
#define SD_IF_COND_ARG       0x1AAu
#define SD_IF_COND_ECHO      0xFFFu
#define SD_OCR_HCS           (1u << 30)
#define SD_OCR_WINDOW        0x00FF8000u
#define SD_OCR_READY         (1u << 31)
#define SD_BUS_WIDTH_4       2u
#define SD_SWITCH_HS         0x80FFFFF1u
#define SD_SWITCH_SIZE       64u
#define SD_SWITCH_GROUP1     16u
#define SD_SWITCH_HS_DONE    1u
#define SD_RCA_SHIFT         16

/* SDSC's byte addresses: the blocks a 32-bit address reaches. */
#define SDSC_BLOCKS          (1u << 23)

/* The CSD's fields in an R2 response, whose words hold its bits 127:8
   (CSD bit n in response bit n - 8): the structure (1: SDHC's block
   addresses) and command class 10, the switch (CMD6). */
#define CSD_STRUCTURE_BIT    126u
#define CSD_CLASS_SWITCH_BIT 94u
#define R2_OFFSET_BITS       8u

/* ADMA2 with 32-bit descriptors (SD Host Controller Simplified
   Specification 1.13.4): a descriptor's length, at most 64 KiB, 0 for
   64 KiB. A read is at most SD_CMD_BLOCKS blocks, its data in descriptors
   of SD_DESC_SIZE, behind a discard descriptor for the part of the first
   block before it and before one for the part of the last block after it. */
#define SD_DESC_SIZE         XSDPS_DESC_MAX_LENGTH
#define SD_DESC_LENGTH(n)    (((n) & 0xFFFFu) << 16)
#define SD_CMD_BLOCKS        8192u
#define SD_DESCS             (SD_CMD_BLOCKS * SD_BLOCK_SIZE / SD_DESC_SIZE + 2u)
_Static_assert(SD_CMD_BLOCKS * SD_BLOCK_SIZE % SD_DESC_SIZE == 0,
               "a read's data in whole descriptors and one before and after it");

/* The controller's settings: 3.3 V, the card's bus powered; the card
   detected by the test level, ADMA2; the data timeout's counter at its
   longest; every status shown. */
#define SD_POWER             (XSDPS_PC_BUS_VSEL_3V3_MASK | XSDPS_PC_BUS_PWR_MASK)
#define SD_HOST_CTRL         (XSDPS_HC_CARD_DET_TL_MASK | XSDPS_HC_CARD_DET_SD_MASK \
                              | XSDPS_HC_DMA_ADMA2_32_MASK)
#define SD_DATA_TIMEOUT      (XSDPS_TC_CNTR_VAL_MASK - 1u)
#define SD_STATUS_ALL        (XSDPS_ERROR_INTR_ALL_MASK << 16 | XSDPS_NORM_INTR_ALL_MASK)
#define SD_READ_MODE         (XSDPS_TM_DMA_EN_MASK | XSDPS_TM_BLK_CNT_EN_MASK | XSDPS_TM_DAT_DIR_SEL_MASK)
#define SD_READ_MULTI_MODE   (SD_READ_MODE | XSDPS_TM_MUL_SIN_BLK_SEL_MASK | XSDPS_TM_AUTO_CMD12_EN_MASK)

/* Time limits, in ms of the global timer: the controller's reset and
   clock, a command and the busy behind it, the card's power-up
   (ACMD41), a read of SD_CMD_BLOCKS blocks at the slowest clock. */
#define SD_RESET_TIMEOUT_MS  100u
#define SD_CMD_TIMEOUT_MS    100u
#define SD_BUSY_TIMEOUT_MS   500u
#define SD_READY_TIMEOUT_MS  1000u
#define SD_READ_TIMEOUT_MS   2000u
#define SD_POWER_UP_MS       1u           /* 74 clocks at SD_INIT_HZ and more. */

/* FAULT_TEST=sdtimeout: the first read of more than SD_FAULT_BLOCKS blocks
   at a clock above SD_DS_HZ given SD_FAULT_MS, so that it times out while
   the card sends (DC-ARCH-BOOT-022). */
#if defined(BOOT_FAULT_TEST_SDTIMEOUT)
#define SD_FAULT_BLOCKS      64u
#define SD_FAULT_MS          1u
#endif

/* One ADMA2 descriptor. */
struct adma2_desc {
    uint32_t attributes;            /* SD_DESC_LENGTH | XSDPS_DESC_... */
    uint32_t address;
} PACKED32;

static struct adma2_desc descs[SD_DESCS] __attribute__((aligned(8)));
static unsigned desc_count;
static uint32_t discard[SD_BLOCK_SIZE / 4];
static uint32_t switch_status[SD_SWITCH_SIZE / 4];
static uint32_t response[4];
static uint32_t rca;
static uint32_t can_switch;             /* CMD6 offered: the CSD's class 10. */
#if defined(BOOT_FAULT_TEST_SDTIMEOUT)
static uint32_t faulted;                /* The test build's one fault made. */
#endif
static struct sd_card card;

static uint32_t reg(uint32_t offset)
{
    return Xil_In32(SD_BASE + offset);
}

static void set_reg(uint32_t offset, uint32_t value)
{
    Xil_Out32(SD_BASE + offset, value);
}

/* The PLL's multiplier, 1 when it is bypassed. */
static uint32_t pll_mult(uint32_t ctrl_address)
{
    uint32_t ctrl = Xil_In32(ctrl_address);

    return ctrl & PLL_BYPASS_FORCE ? 1u : PLL_FDIV(ctrl);
}

/* The SDIO reference's frequency in Hz, from ps7_init's CPU clock back to
   PS_CLK, then forward through the reference's PLL and divider. */
static uint32_t sdio_ref_hz(void)
{
    static const uint32_t cpu_src[] = { SLCR_ARM_PLL_CTRL, SLCR_ARM_PLL_CTRL,
                                        SLCR_DDR_PLL_CTRL, SLCR_IO_PLL_CTRL };
    static const uint32_t sdio_src[] = { SLCR_IO_PLL_CTRL, SLCR_IO_PLL_CTRL,
                                         SLCR_ARM_PLL_CTRL, SLCR_DDR_PLL_CTRL };
    uint32_t cpu = Xil_In32(SLCR_ARM_CLK_CTRL), sdio = Xil_In32(SLCR_SDIO_CLK_CTRL);
    uint32_t ps_khz, cpu_mult = pll_mult(cpu_src[CLK_SRCSEL(cpu)]);
    uint32_t sdio_div = CLK_DIVISOR(sdio);

    /* In kHz, so that no product leaves 32 bits. */
    ps_khz = ps7_cpu_hz() / HZ_PER_KHZ * CLK_DIVISOR(cpu) / (cpu_mult ? cpu_mult : 1u);
    return ps_khz * pll_mult(sdio_src[CLK_SRCSEL(sdio)]) / (sdio_div ? sdio_div : 1u) * HZ_PER_KHZ;
}

/* Waits until every bit of mask is set in the normal status, an error is
   shown or ms pass: 0, or the error bits into *errors and 1, or 2 on the
   time limit. The bits of mask are cleared. */
static int wait_status(uint32_t mask, uint32_t ms, uint32_t *errors)
{
    uint32_t start = timer_now(), status;

    for (;;) {
        status = reg(XSDPS_NORM_INTR_STS_OFFSET);
        if (status & XSDPS_INTR_ERR_MASK) {
            *errors = status >> 16;
            return 1;
        }
        if ((status & mask) == mask) {
            set_reg(XSDPS_NORM_INTR_STS_OFFSET, mask);
            return 0;
        }
        if (timer_now() - start > timer_ticks(ms)) {
            *errors = 0;
            return 2;
        }
    }
}

/* Resets the reset bits of the software reset register and waits until
   the controller has cleared them: non-zero on the time limit. */
static int reset(uint32_t lines)
{
    uint32_t start = timer_now();

    Xil_Out8(SD_BASE + XSDPS_SW_RST_OFFSET, (uint8_t)lines);
    while (Xil_In8(SD_BASE + XSDPS_SW_RST_OFFSET) & lines)
        if (timer_now() - start > timer_ticks(SD_RESET_TIMEOUT_MS))
            return 1;
    return 0;
}

/* After a failed command: the command and data lines reset and the
   status cleared, so that the next command starts clean. */
static void recover(void)
{
    reset(XSDPS_SWRST_CMD_LINE_MASK | XSDPS_SWRST_DAT_LINE_MASK);
    set_reg(XSDPS_NORM_INTR_STS_OFFSET, SD_STATUS_ALL);
}

/* Sends cmd (as the command register takes it) with arg, mode the
   transfer mode, and waits for its response, and for the busy behind an
   R1b; the response's words into response[]. SD_NO_RESPONSE, the
   index and the error bits in the marker's detail, on a failure. */
static uint32_t command(uint32_t cmd, uint32_t arg, uint32_t mode)
{
    uint32_t inhibit = XSDPS_PSR_INHIBIT_CMD_MASK, errors = 0, start = timer_now(), i;
    int busy = (cmd & XSDPS_CMD_RESP_SEL_MASK) == XSDPS_CMD_RESP_L48_BSY_CHK_MASK;

    /* The lines free; the data line too for data or a busy. */
    if (busy || (cmd & XSDPS_DAT_PRESENT_SEL_MASK))
        inhibit |= XSDPS_PSR_INHIBIT_DAT_MASK;
    while (reg(XSDPS_PRES_STATE_OFFSET) & inhibit)
        if (timer_now() - start > timer_ticks(SD_CMD_TIMEOUT_MS))
            goto failed;

    /* The command, then its response (and the busy's end). */
    set_reg(XSDPS_NORM_INTR_STS_OFFSET, SD_STATUS_ALL);
    set_reg(XSDPS_ARGMT_OFFSET, arg);
    set_reg(XSDPS_XFER_MODE_OFFSET, cmd << 16 | mode);
    if (wait_status(XSDPS_INTR_CC_MASK, SD_CMD_TIMEOUT_MS, &errors))
        goto failed;
    if (busy && wait_status(XSDPS_INTR_TC_MASK, SD_BUSY_TIMEOUT_MS, &errors))
        goto failed;
    for (i = 0; i < 4; i++)
        response[i] = reg(XSDPS_RESP0_OFFSET + 4 * i);
    SD_TRACE("sd: cmd%" PRIu32 " %08" PRIx32 " ok %08" PRIx32 " %08" PRIx32 "\n",
             SD_CMD_INDEX(cmd), arg, response[0], response[3]);
    return SD_OK;

failed:
    SD_TRACE("sd: cmd%" PRIu32 " %08" PRIx32 " failed: errors %04" PRIx32 " status %08" PRIx32
             " present %08" PRIx32 " host %08" PRIx32 " clock %08" PRIx32 "\n",
             SD_CMD_INDEX(cmd), arg, errors, reg(XSDPS_NORM_INTR_STS_OFFSET),
             reg(XSDPS_PRES_STATE_OFFSET), reg(XSDPS_HOST_CTRL1_OFFSET), reg(XSDPS_CLK_CTRL_OFFSET));
    boot_alive.detail = SD_CMD_INDEX(cmd) << 16 | errors;
    recover();
    return SD_NO_RESPONSE;
}

/* An application command: CMD55 with the card's RCA, then cmd. */
static uint32_t app_command(uint32_t cmd, uint32_t arg)
{
    uint32_t err = command(SD_CMD_APP, rca << SD_RCA_SHIFT, 0);

    return err ? err : command(cmd, arg, 0);
}

/* Bit n of the CSD, from the last R2 response. */
static uint32_t csd_bit(uint32_t n)
{
    n -= R2_OFFSET_BITS;
    return response[n / 32] >> (n % 32) & 1u;
}

/* The card's clock at most hz: the SD clock off, the divider set, the
   controller's clock stable, the SD clock on. SD_NO_CLOCK where no
   divider brings the reference down to hz. */
static uint32_t clock_set(uint32_t hz)
{
    uint32_t ref = sdio_ref_hz(), div = 1, start;

    while (ref / div > hz && div < SD_DIV_MAX)
        div <<= 1;
    if (ref / div > hz)
        return SD_NO_CLOCK;
    set_reg(XSDPS_CLK_CTRL_OFFSET, SD_DATA_TIMEOUT << 16);
    set_reg(XSDPS_CLK_CTRL_OFFSET, SD_DATA_TIMEOUT << 16 | (div / 2) << XSDPS_CC_DIV_SHIFT
                                   | XSDPS_CC_INT_CLK_EN_MASK);
    start = timer_now();
    while (!(reg(XSDPS_CLK_CTRL_OFFSET) & XSDPS_CC_INT_CLK_STABLE_MASK))
        if (timer_now() - start > timer_ticks(SD_RESET_TIMEOUT_MS))
            return SD_NO_CLOCK;
    set_reg(XSDPS_CLK_CTRL_OFFSET, reg(XSDPS_CLK_CTRL_OFFSET) | XSDPS_CC_SD_CLK_EN_MASK);
    card.hz = ref / div;
    SD_TRACE("sd: clock %" PRIu32 " Hz, reference %" PRIu32 " Hz / %" PRIu32 ", clock %08" PRIx32 "\n",
             card.hz, ref, div, reg(XSDPS_CLK_CTRL_OFFSET));
    return SD_OK;
}

/* The descriptor table emptied. */
static void desc_start(void)
{
    desc_count = 0;
}

/* Descriptors for length bytes into address, each at most SD_DESC_SIZE. */
static void desc_add(uintptr_t address, uint32_t length)
{
    while (length) {
        uint32_t part = length < SD_DESC_SIZE ? length : SD_DESC_SIZE;

        descs[desc_count].attributes = SD_DESC_LENGTH(part) | XSDPS_DESC_TRAN | XSDPS_DESC_VALID;
        descs[desc_count].address = (uint32_t)address;
        desc_count++;
        address += part;
        length -= part;
    }
}

/* Reads blocks blocks of size bytes with cmd, the card's address arg,
   into the descriptors' places: CMD18 always in the multiple-block mode
   with auto CMD12, which ends it, whatever the count; SD_READ_ERROR, the
   error bits in the marker's detail, or SD_READ_SLOW on a failure, after
   which a CMD18 is stopped by CMD12. */
static uint32_t read_blocks(uint32_t cmd, uint32_t arg, uint32_t blocks, uint32_t size)
{
    uint32_t err, errors = 0, limit = SD_READ_TIMEOUT_MS;
    int waited;

#if defined(BOOT_FAULT_TEST_SDTIMEOUT)
    /* The test build's fault, once. */
    if (!faulted && card.hz > SD_DS_HZ && blocks > SD_FAULT_BLOCKS) {
        faulted = 1;
        limit = SD_FAULT_MS;
    }
#endif

    descs[desc_count - 1].attributes |= XSDPS_DESC_END;
    set_reg(XSDPS_ADMA_SAR_OFFSET, (uint32_t)(uintptr_t)descs);
    set_reg(XSDPS_BLK_SIZE_OFFSET, blocks << 16 | size);
    err = command(cmd, arg, cmd == SD_CMD_READ_MULTI ? SD_READ_MULTI_MODE : SD_READ_MODE);
    if (err)
        return err;
    waited = wait_status(XSDPS_INTR_TC_MASK, limit, &errors);
    if (waited == 0)
        return SD_OK;
    SD_TRACE("sd: read of %" PRIu32 " x %" PRIu32 " at %08" PRIx32 " failed (%d): errors %04" PRIx32
             " present %08" PRIx32 " adma %08" PRIx32 "\n", blocks, size, arg, waited, errors,
             reg(XSDPS_PRES_STATE_OFFSET), reg(XSDPS_ADMA_SAR_OFFSET));
    recover();
    if (cmd == SD_CMD_READ_MULTI)
        command(SD_CMD_STOP, 0, 0);
    boot_alive.detail = errors;
    return waited == 1 ? SD_READ_ERROR : SD_READ_SLOW;
}

/* The card with its RCA, in its stand-by state: its CSD read (SDHC or
   SDSC, CMD6 offered), then selected, with 512-byte blocks. */
static uint32_t identify(void)
{
    uint32_t err = command(SD_CMD_CSD, rca << SD_RCA_SHIFT, 0);

    if (err)
        return err;
    card.high_capacity = csd_bit(CSD_STRUCTURE_BIT) != 0;
    can_switch = csd_bit(CSD_CLASS_SWITCH_BIT);
    err = command(SD_CMD_SELECT, rca << SD_RCA_SHIFT, 0);
    if (!err && !card.high_capacity)
        err = command(SD_CMD_BLOCKLEN, SD_BLOCK_SIZE, 0);
    return err;
}

/* The card as the BootROM left it, selected: deselected, a new RCA, then
   identified. */
static uint32_t take_over(void)
{
    uint32_t err = clock_set(SD_DS_HZ);

    if (err)
        return err;
    command(SD_CMD_DESELECT, 0, 0);
    err = command(SD_CMD_RCA, 0, 0);
    if (err)
        return err;
    rca = response[0] >> SD_RCA_SHIFT;
    return identify();
}

/* The card initialised in full: idle, its voltage checked (CMD8, which a
   version 1 card does not answer), powered up (ACMD41), its CID read, its
   RCA asked for, then identified at default speed's clock. */
static uint32_t initialise(void)
{
    uint32_t err = clock_set(SD_INIT_HZ), hcs = 0, start;

    if (err)
        return err;
    delay_ms(SD_POWER_UP_MS);
    command(SD_CMD_GO_IDLE, 0, 0);
    if (command(SD_CMD_IF_COND, SD_IF_COND_ARG, 0) == SD_OK
        && (response[0] & SD_IF_COND_ECHO) == SD_IF_COND_ARG)
        hcs = SD_OCR_HCS;

    /* ACMD41 until the card is ready. */
    rca = 0;
    start = timer_now();
    do {
        if (timer_now() - start > timer_ticks(SD_READY_TIMEOUT_MS))
            return SD_NO_CARD;
        err = app_command(SD_CMD_OP_COND, hcs | SD_OCR_WINDOW);
    } while (err || !(response[0] & SD_OCR_READY));

    err = command(SD_CMD_ALL_CID, 0, 0);
    if (!err)
        err = command(SD_CMD_RCA, 0, 0);
    if (err)
        return err;
    rca = response[0] >> SD_RCA_SHIFT;
    err = clock_set(SD_DS_HZ);
    return err ? err : identify();
}

/* High speed by CMD6, function group 1: the card's status tells whether
   it switched; the controller's high speed then, and its clock. */
static uint32_t high_speed(void)
{
    desc_start();
    desc_add((uintptr_t)switch_status, SD_SWITCH_SIZE);
    uint32_t err = read_blocks(SD_CMD_SWITCH, SD_SWITCH_HS, 1, SD_SWITCH_SIZE);

    SD_TRACE("sd: switch %04" PRIx32 ", group 1 %02x\n", err,
             ((const uint8_t *)switch_status)[SD_SWITCH_GROUP1]);
    if (err || (((const uint8_t *)switch_status)[SD_SWITCH_GROUP1] & 0xFu) != SD_SWITCH_HS_DONE)
        return SD_OK;               /* Default speed stays. */
    set_reg(XSDPS_HOST_CTRL1_OFFSET, reg(XSDPS_HOST_CTRL1_OFFSET) | XSDPS_HC_SPEED_MASK);
    card.high_speed = 1;
    return clock_set(SD_HS_HZ);
}

/* The controller and the card brought up, into card. */
static uint32_t bring_up(int safe)
{
    uint32_t err;

    card.high_capacity = card.high_speed = card.taken_over = 0;

    /* The controller reset whole and set up; the card keeps its state. */
    if (reset(XSDPS_SWRST_ALL_MASK))
        return SD_NO_CLOCK;
    SD_TRACE("sd: reset: present %08" PRIx32 " host %08" PRIx32 " caps %08" PRIx32 " version %08" PRIx32 "\n",
             reg(XSDPS_PRES_STATE_OFFSET), reg(XSDPS_HOST_CTRL1_OFFSET), reg(XSDPS_CAPS_OFFSET),
             reg(XSDPS_HOST_CTRL_VER_OFFSET & ~3u));
    set_reg(XSDPS_HOST_CTRL1_OFFSET, SD_POWER << 8 | SD_HOST_CTRL);
    set_reg(XSDPS_NORM_INTR_STS_EN_OFFSET, SD_STATUS_ALL);
    SD_TRACE("sd: set up: present %08" PRIx32 " host %08" PRIx32 "\n",
             reg(XSDPS_PRES_STATE_OFFSET), reg(XSDPS_HOST_CTRL1_OFFSET));

    /* The BootROM's card taken over, or a card initialised in full: each
       ends with the card selected. */
    err = take_over();
    card.taken_over = err == SD_OK;
    SD_TRACE("sd: take-over %s, rca %04" PRIx32 "\n", err ? "failed" : "done", rca);
    if (err)
        err = initialise();
    if (err)
        return err;

    /* 4 bits, then high speed. */
    err = app_command(SD_CMD_BUS_WIDTH, SD_BUS_WIDTH_4);
    if (err)
        return err;
    set_reg(XSDPS_HOST_CTRL1_OFFSET, reg(XSDPS_HOST_CTRL1_OFFSET) | XSDPS_HC_BUS_WIDTH_4);
    return !safe && can_switch ? high_speed() : SD_OK;
}

/* See sd.h. */
uint32_t sd_init(int safe, struct sd_card *found)
{
    uint32_t err = bring_up(safe);

    *found = card;
    return err;
}

/* See sd.h. */
uint32_t sd_read(uint32_t lba, uint32_t skip, uintptr_t dest, uint32_t length)
{
    if ((dest | skip | length) % 4 || skip >= SD_BLOCK_SIZE)
        return SD_BAD_REQUEST;
    if (!card.high_capacity
        && (uint64_t)lba + ((uint64_t)skip + length + SD_BLOCK_SIZE - 1) / SD_BLOCK_SIZE > SDSC_BLOCKS)
        return SD_BAD_REQUEST;

    /* At most SD_CMD_BLOCKS blocks a command, the parts of its first and
       last block outside the request into the discard buffer. */
    while (length) {
        uint32_t blocks = length > SD_CMD_BLOCKS * SD_BLOCK_SIZE ? SD_CMD_BLOCKS
                        : (skip + length + SD_BLOCK_SIZE - 1) / SD_BLOCK_SIZE;
        uint32_t data, tail, err;

        if (blocks > SD_CMD_BLOCKS)
            blocks = SD_CMD_BLOCKS;
        data = blocks * SD_BLOCK_SIZE - skip;
        if (data > length)
            data = length;
        tail = blocks * SD_BLOCK_SIZE - skip - data;

        desc_start();
        desc_add((uintptr_t)discard, skip);
        desc_add(dest, data);
        desc_add((uintptr_t)discard, tail);
        err = read_blocks(SD_CMD_READ_MULTI, card.high_capacity ? lba : lba * SD_BLOCK_SIZE,
                          blocks, SD_BLOCK_SIZE);
        if (err)
            return err;
        lba += blocks;
        dest += data;
        length -= data;
        skip = 0;
    }
    return SD_OK;
}

/* See sd.h. */
uint32_t sd_fall_back(void)
{
    if (card.hz <= SD_DS_HZ || clock_set(SD_DS_HZ) != SD_OK)
        return 0;
    return card.hz;
}
