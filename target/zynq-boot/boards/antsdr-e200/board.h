/*
 * board.h: the AntSDR E200's board description for the boot loader: its
 * DDR, its QSPI flash and the flash's clock, its console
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
 * Everything the sources take from the board, chosen by the Makefile's
 * BOARD (boards/<board>/board.h). Clocks, pins and the DDR controller's
 * settings are not here: they come with the design's ps7_init.tcl
 * (PS7_INIT).
 *
 * The QSPI flash's clock (DC-HW-E200-002): the reference at 150 MHz
 * (IO PLL 1800 MHz / 12), divided by 2 in the controller, 75 MHz, with
 * quad I/O reads (EBh) for the W25Q256JV: mode byte 0xFF (no continuous
 * read), two dummy bytes, no loopback clock. Linux takes the same 150 MHz
 * reference and divides it by 4 itself, so the loader leaves it as it is.
 * The safe clock, 37.5 MHz (baud code 1), is taken after a boot that did
 * not finish and when a transfer at 75 MHz fails (DC-ARCH-BOOT-018).
 */

#ifndef __ZYNQ_BOOT_BOARD_H__
#define __ZYNQ_BOOT_BOARD_H__

#include "xparameters.h"

/* The board in the loader's first line: its directory's name
   (DC-ARCH-BOOT-019). */
#define BOARD_NAME             "antsdr-e200"

/* One MT41K256M16, 512 MiB at 0: DDR ends here. */
#define BOARD_DDR_END          0x20000000u

/* The QSPI flash's linear window: the first 16 MiB of the W25Q256JV
   (3-byte addresses). */
#define BOARD_FLASH_SIZE       0x01000000u

/* The flash's clock and read command (qspi.c): IO PLL / 12 = 150 MHz,
   then / 2 in the controller (baud code 0) = 75 MHz, the loopback clock
   off (LPBK_DLY_ADJ 0: no feedback clock on MIO8); linear mode, mode
   bits 0xFF, 2 dummy bytes, EBh. */
#define BOARD_QSPI_REF_DIVISOR 12u
#define BOARD_QSPI_BAUD_CODE   0u
#define BOARD_QSPI_SAFE_BAUD_CODE 1u   /* 37.5 MHz */
#define BOARD_QSPI_LPBK_DLY_ADJ 0u
#define BOARD_LQSPI_CFG        0x82FF02EBu

/* The LED the loader drives (DC-ARCH-BOOT-014): PS_LED0 on MIO0, the red
   LED D17 through Q8 (2N7002), lit when the pin is high. */
#define BOARD_LED_MIO          0u
#define BOARD_LED_ACTIVE_HIGH  1

/* The console: UART0 on MIO 14-15, the board's USB serial, set up by
   ps7_init's peripherals table (115200 baud 8N1). */
#define BOARD_CONSOLE          XPS_UART0_BASEADDR

#endif /* __ZYNQ_BOOT_BOARD_H__ */
