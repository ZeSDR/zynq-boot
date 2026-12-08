/*
 * main.c: the boot loader's sequence: ps7_init, console, the PL, Linux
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
 * ps7_init's tables in the order the Tcl script runs them (MIO, PLLs,
 * clocks, DDR, peripherals); the console is up only after the last, which
 * sets its UART up. Each step is recorded in the alive marker, so a
 * loader that stops before the console shows over JTAG where it stopped.
 * Then the QSPI flash's clock within its limit, and what the image holds
 * behind the loader: the bitstream into the PL, linux.img into DDR, the
 * watchdog armed, the hand-over to the kernel. The image is the flash's
 * (boot_next), or BOOT.BIN on a microSD card when the BootROM booted from
 * one (boot_next_sd, DC-ARCH-BOOT-021); BOOT_MODE, read first, says which.
 * With the loader alone in the image, or with a bitstream and no
 * linux.img, the MMU and caches go on and the loader idles: it stays in
 * on-chip RAM and does not touch the flash, which can be rewritten under
 * it. The diagnostics build (BOOT_DIAG) measures DDR, the flash and, from
 * a card, the card, tests all of DDR and idles, whatever the image holds.
 */

#include "boot/main.h"
#include "board.h"
#include "common/common.h"
#include "cpu/handoff.h"
#include "boot/fat.h"
#include "boot/image.h"
#include "drivers/led.h"
#include "tools/memspeed.h"
#include "tools/memtest.h"
#include "tools/sdspeed.h"
#include "cpu/mmu.h"
#include "drivers/pcap.h"
#include "drivers/ps7.h"
#include "drivers/qspi.h"
#include "drivers/resets.h"
#include "drivers/sd.h"
#include "cpu/start.h"
#include "drivers/uart.h"
#include "drivers/watchdog.h"
#include "revision.h"                   /* Generated: BOOT_REVISION (Makefile). */

#include "xil_io.h"
#include "xparameters.h"


/* DDR from 0 to the board's BOARD_DDR_END; the CPU sees none in the
   first 1 MiB until on-chip RAM is moved high (UG585 29.4). */
#define DDR_START  0x00100000u
#define DDR_BLOCK  0x01000000u   /* 16 MiB per progress step. */

/* The speed test's block: 64 MiB, far more than the caches. */
#define SPEED_START 0x01000000u
#define SPEED_SIZE  0x04000000u

/* The QSPI flash's linear window, BOARD_FLASH_SIZE bytes. Its speed is
   measured from 64 KiB on (REQ-BOOT-DIAG-003). */
#define FLASH_CHECK_START 0x00010000u

/* FAULT_TEST=qspibad: the bitstream's first transfer from the flash, at
   its fast clock alone, begins this far into its data, past its sync word,
   so that the PL does not configure and the transfer is made again at the
   flash's safe clock (DC-ARCH-BOOT-018). */
#if defined(BOOT_FAULT_TEST_QSPIBAD)
#define FAULT_BITSTREAM_SKIP 64u
#else
#define FAULT_BITSTREAM_SKIP 0u
#endif

#if defined(BOOT_FAULT_TEST_WATCHDOG)
#define SLCR_UNLOCK_REG     (XPS_SYS_CTRL_BASEADDR + 0x008u)
#define SLCR_UNLOCK_KEY     0xDF0Du
#define SLCR_REBOOT_STATUS  (XPS_SYS_CTRL_BASEADDR + 0x258u)
/* The test's pass in REBOOT_STATE, bits 25:24 (a test build runs no
   Linux, whose bits they are). */
#define WATCHDOG_TEST_SHIFT 24u
#define WATCHDOG_TEST_MASK  (3u << WATCHDOG_TEST_SHIFT)
#endif

/* The first timeout of the system watchdog, armed for the kernel's start
   (DC-ARCH-BOOT-013); Linux takes it over with its own. */
#define WATCHDOG_FIRST_S  30u

/* The boot mode the BootROM booted by (UG585 B.28, BOOT_MODE[2:0]): a
   microSD card (DC-ARCH-BOOT-021); every other mode boots from the flash. */
#define SLCR_BOOT_MODE    (XPS_SYS_CTRL_BASEADDR + 0x25Cu)
#define BOOT_MODE_MASK    7u
#define BOOT_MODE_SD      5u

/* Booted from a card, the bitstream's staging buffer in DDR: at DDR's end,
   on a page (DC-ARCH-BOOT-008). */
#define STAGE_ALIGN       0x1000u


/* One ps7_init table; a poll that gives up ends the boot here. */
static void run(enum ps7_table table)
{
    if (ps7_run(table))
        boot_idle(POST_POLL);
}

#if !defined(BOOT_DIAG)
/* The end of a boot whose tables were looked for: without a partition
   table the MMU and caches on, and idle; a broken one an error. */
static void image_checked(enum image_status status, uint32_t where)
{
    switch (status) {
    case IMAGE_NONE:
        mmu_on();
        boot_idle(POST_DONE);
    case IMAGE_BAD:
        boot_alive.detail = where;
        printf("!image: partition table broken at %08" PRIx32 "\n", where);
        boot_idle(IMAGE_ERR_TABLE);
    case IMAGE_OK:
        break;
    }
    boot_alive.post = POST_IMAGE_FOUND;
    led_set(1);                     /* On while the containers move. */
}

/* A transfer that failed for good: said, and the end. */
static void __attribute__((noreturn)) transfer_failed(const char *what, uint32_t err)
{
    printf("!%s failed, %04" PRIx32 "\n", what, err);
    boot_idle(err);
}

/* The PL configured: ps7_post_config, the console's line, from start on. */
static void pl_configured(uint32_t length, uint32_t start)
{
    run(PS7_TABLE_POST_CONFIG);
    if (timer_ms(pcap_power_wait))      /* After a power-on. */
        printf("PL power-on reset: waited %" PRIu32 " ms\n", timer_ms(pcap_power_wait));
    printf("PL configured: %" PRIu32 " bytes in %" PRIu32 " ms\n", length, timer_ms(timer_now() - start));
}

/* The PL done; with no linux.img the end, the PL only, idle as without an
   image. How long the PL's power-on reset was waited for is in the
   marker's detail: only a power-on shows more than 0. */
static void pl_step(const struct image *image)
{
    boot_alive.detail = timer_us(pcap_power_wait);
    boot_alive.post = POST_PL;
    if (image->linux.length == 0) {
        led_set(0);
        mmu_on();
        boot_idle(POST_PL);
    }
}

/* linux.img in DDR, copied in ms: the console's line, the watchdog, the
   kernel. The MMU and the data cache are off. */
static void __attribute__((noreturn)) linux_start(const struct image *image, uint32_t ms)
{
    led_set(0);                     /* The last transfer done. */
    boot_alive.post = POST_LINUX;
    printf("linux.img: %" PRIu32 " bytes to %08" PRIx32 " in %" PRIu32 " ms, entry %08" PRIx32 "\n",
           image->linux.length, image->linux.load, ms, image->linux.entry);
    reset_booting_set();            /* Cleared by the system, its boot done. */
    watchdog_arm(WATCHDOG_FIRST_S);
    boot_alive.post = POST_HANDOFF;
    uart_drain();
    handoff(image->linux.load, image->linux.entry);
}

/* A full image in the flash (DC-ARCH-BOOT-006 to -009): the bitstream
   through the PCAP into the PL, ps7_post_config, linux.img by the DMA in
   loopback into DDR, the watchdog, the kernel. A transfer that fails at
   the flash's fast clock is read once more at its safe one. With safe the
   flash runs at its safe clock from the start. */
static void __attribute__((noreturn)) boot_next(int safe)
{
    struct image image;
    uint32_t where = 0, err, t, skip = safe ? 0 : FAULT_BITSTREAM_SKIP;

    image_checked(image_find(QSPI_WINDOW, BOARD_FLASH_SIZE, BOARD_FLASH_SIZE, &image, &where), where);
    if (image.bitstream.length) {
        t = timer_now();
        err = pcap_load_bitstream(image.bitstream.offset + skip, image.bitstream.length);
        if (err && qspi_fall_back()) {
            printf("!pcap: bitstream failed, %04" PRIx32 ": again at the flash's safe clock\n", err);
            err = pcap_load_bitstream(image.bitstream.offset, image.bitstream.length);
        }
        if (err)
            transfer_failed("pcap: bitstream", err);
        pl_configured(image.bitstream.length, t);
    }
    pl_step(&image);

    t = timer_now();
    err = pcap_copy(image.linux.offset, image.linux.load, image.linux.length);
    if (err && qspi_fall_back()) {
        printf("!pcap: linux.img failed, %04" PRIx32 ": again at the flash's safe clock\n", err);
        err = pcap_copy(image.linux.offset, image.linux.load, image.linux.length);
    }
    if (err)
        transfer_failed("pcap: linux.img", err);
    linux_start(&image, timer_ms(timer_now() - t));
}

/* length bytes of BOOT.BIN from offset into dest; a read that fails at the
   card's fast clock is read once more at default speed's
   (DC-ARCH-BOOT-022). */
static uint32_t card_read(const struct fat_file *file, uint32_t offset, uintptr_t dest,
                          uint32_t length, const char *what)
{
    uint32_t err = fat_read(file, offset, dest, length);

    if (err && sd_fall_back()) {
        printf("!sd: %s failed, %04" PRIx32 ": again at default speed\n", what, err);
        err = fat_read(file, offset, dest, length);
    }
    return err;
}

/* Where the bitstream is staged in DDR, at its end; 0 where it would lie
   over linux.img. */
static uintptr_t bitstream_stage(const struct image *image)
{
    uint32_t length = image->bitstream.length, stage, load = image->linux.load;

    if (length > BOARD_DDR_END - DDR_START)
        return 0;
    stage = (BOARD_DDR_END - length) & ~(STAGE_ALIGN - 1u);
    if (image->linux.length && (stage < load ? load - stage < length : stage - load < image->linux.length))
        return 0;
    return stage;
}

/* The card set up and BOOT.BIN found, its reads too once more at default
   speed's clock after a failure (DC-ARCH-BOOT-022): the console's line,
   the steps. */
static void card_ready(struct fat_file *file, int safe)
{
    struct sd_card card;
    uint32_t t = timer_now(), err = sd_init(safe, &card), hz;

    if (err)
        transfer_failed("sd: the card", err);
    boot_alive.post = POST_SD_READY;
    err = fat_open_bootbin(file);
    hz = err ? sd_fall_back() : 0;
    if (hz) {
        printf("!fat: BOOT.BIN failed, %04" PRIx32 ": again at default speed\n", err);
        err = fat_open_bootbin(file);
        card.hz = hz;
    }
    if (err)
        transfer_failed("fat: BOOT.BIN", err);
    boot_alive.post = POST_BOOTBIN;
    printf("sd: %s, 4 bits, %" PRIu32 " MHz, %s, BOOT.BIN in %" PRIu32 " ms\n",
           card.high_capacity ? "SDHC" : "SDSC", (card.hz + HZ_PER_MHZ / 2) / HZ_PER_MHZ,
           card.taken_over ? "from the BootROM" : "initialised", timer_ms(timer_now() - t));
}

/* A full image as BOOT.BIN on a microSD card (DC-ARCH-BOOT-021): its boot
   header with the tables read into on-chip RAM; the bitstream read into
   its staging buffer and sent by the PCAP while linux.img is read by the
   card's DMA straight to its load address (DC-ARCH-BOOT-008); the PL's
   DONE, ps7_post_config; the watchdog, the kernel. With safe the card
   runs at default speed from the start. */
static void __attribute__((noreturn)) boot_next_sd(int safe)
{
    static uint32_t tables[IMAGE_TABLES_SIZE / 4];
    struct fat_file file;
    struct image image;
    uint32_t where = 0, err, t_pl = 0, ms = 0, t;
    uintptr_t stage = 0;

    card_ready(&file, safe);
    err = card_read(&file, 0, (uintptr_t)tables, IMAGE_TABLES_SIZE, "the boot header");
    if (err)
        transfer_failed("sd: the boot header", err);
    image_checked(image_find((uintptr_t)tables, IMAGE_TABLES_SIZE, file.size, &image, &where), where);

    /* The bitstream staged, and the PCAP started on it. */
    if (image.bitstream.length) {
        t_pl = timer_now();
        stage = bitstream_stage(&image);
        if (stage == 0)
            transfer_failed("image: the bitstream's staging buffer", IMAGE_ERR_STAGE);
        err = card_read(&file, image.bitstream.offset, stage, image.bitstream.length, "bitstream");
        if (err)
            transfer_failed("sd: bitstream", err);
        err = pcap_bitstream_start(stage, image.bitstream.length);
        if (err)
            transfer_failed("pcap: bitstream", err);
    }

    /* linux.img while the PCAP sends the bitstream. */
    if (image.linux.length) {
        t = timer_now();
        err = card_read(&file, image.linux.offset, image.linux.load, image.linux.length, "linux.img");
        if (err)
            transfer_failed("sd: linux.img", err);
        ms = timer_ms(timer_now() - t);
    }

    if (image.bitstream.length) {
        err = pcap_bitstream_done();
        if (err)
            transfer_failed("pcap: bitstream", err);
        pl_configured(image.bitstream.length, t_pl);
    }
    pl_step(&image);
    linux_start(&image, ms);
}
#endif

/* The boot loader's sequence, from boot_start; ends in the hand-over to
   the kernel, or in boot_idle with the POST code that tells how far it
   got. */
void boot_main(void)
{
    /* The boot mode first: the image is the card's or the flash's. */
    int from_sd = (Xil_In32(SLCR_BOOT_MODE) & BOOT_MODE_MASK) == BOOT_MODE_SD;
    uint32_t reason;

    if (!ps7_silicon_supported())
        boot_idle(POST_SILICON);
    run(PS7_TABLE_MIO);
    run(PS7_TABLE_PLL);
    run(PS7_TABLE_CLOCK);
    led_init();                     /* The LED off from here on. */
    boot_alive.post = POST_CLOCKS;
    run(PS7_TABLE_DDR);
    boot_alive.post = POST_DDR;
    run(PS7_TABLE_PERIPHERALS);
    boot_alive.post = POST_CONSOLE;

    printf("\nzynq-boot " BOOT_REVISION "@" BOARD_NAME "\n");     /* The first line, the readers' anchor. */

    /* The flash's clock: the board's, or after a boot that did not
       finish, which wrong data from the fast clock may have ended, its
       safe one (DC-ARCH-BOOT-018); from a card, the card's likewise
       (DC-ARCH-BOOT-022). */
    reason = reset_reason_take();
    qspi_setup(reason & RESET_BOOTING);
    if (reason & RESET_BOOTING)
        printf("the last boot did not finish: the %s at its safe clock\n", from_sd ? "card" : "flash");

    /* Test builds only (make FAULT_TEST=...): a wrong memory access,
       to see the fault handler on the board; or a hang with the system
       watchdog armed, to see it reset the board. */
#if defined(BOOT_FAULT_TEST_UNALIGNED)
    {
        /* Volatile, so GCC cannot see the odd address: with a constant it
           splits the read into byte loads (-mno-unaligned-access), which
           do not fault. A word load is strongly ordered here: it aborts. */
        volatile uint32_t address = DDR_START + 1;

        printf("fault test: unaligned word read at %08" PRIx32 "\n", address);
        (void)*(volatile uint32_t *)address;
    }
#elif defined(BOOT_FAULT_TEST_UNMAPPED)
    {
        const uint32_t address = 0x00030000u;       /* Reserved (UG585 Table 29-1). */

        printf("fault test: read at %08" PRIx32 ", behind the on-chip RAM\n", address);
        (void)*(volatile uint32_t *)address;
    }
#elif defined(BOOT_FAULT_TEST_WATCHDOG)
    {
        /* REBOOT_STATE, the top byte of REBOOT_STATUS, survives every
           reset but a power-on (DC-HW-ZYNQ-008) and counts the test's
           passes: a hang after a finished boot, RESET_BOOTING clear; a
           hang within a boot, RESET_BOOTING set, the next boot at the
           flash's safe clock; then idle as without an image. */
        uint32_t pass = (reason & WATCHDOG_TEST_MASK) >> WATCHDOG_TEST_SHIFT;

        Xil_Out32(SLCR_UNLOCK_REG, SLCR_UNLOCK_KEY);
        if (pass < 2) {
            Xil_Out32(SLCR_REBOOT_STATUS, (pass + 1) << WATCHDOG_TEST_SHIFT);
            if (pass == 1)
                reset_booting_set();
            printf("fault test: hang %s, the watchdog armed for %" PRIu32 " ms\n",
                   pass ? "within a boot" : "after a boot", watchdog_arm(2));
            for (;;)
                ;
        }
        Xil_Out32(SLCR_REBOOT_STATUS, 0);
        printf("fault test: back, REBOOT_STATUS %08" PRIx32 "\n", reason);
        mmu_on();
        boot_idle(POST_DONE);
    }
#endif

#if defined(BOOT_DIAG)
    /* Diagnostics build only (make DIAG=1): DDR's and the flash's
       speed uncached, then with the MMU and caches on, and the memory
       test. They take about ten seconds, in which JTAG must leave the
       flash and DDR alone. */
    memspeed("MMU and caches off", SPEED_START, SPEED_SIZE);
    flashspeed("uncached", FLASH_CHECK_START, BOARD_FLASH_SIZE - FLASH_CHECK_START);
    if (from_sd)                    /* The card's DMA past the caches. */
        sdspeed(SPEED_START, BOARD_DDR_END - SPEED_START);
    mmu_on();
    memspeed("MMU and data cache on", SPEED_START, SPEED_SIZE);
    flashspeed("cached", FLASH_CHECK_START, BOARD_FLASH_SIZE - FLASH_CHECK_START);

    boot_alive.post = POST_MEMTEST_RUN;
    if (memtest(DDR_START, BOARD_DDR_END, DDR_BLOCK))
        boot_idle(POST_MEMTEST_BAD);
    /* The diagnostics build stays here, also with a full image. */
    boot_idle(POST_DONE);
#else
    if (from_sd)
        boot_next_sd(reason & RESET_BOOTING);
    boot_next(reason & RESET_BOOTING);
#endif
}
