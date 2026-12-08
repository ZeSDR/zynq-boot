/*
 * board.h: the PlutoSky R2's board description for the boot loader: its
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
 * BOARD (boards/<board>/board.h), for OpenSourceSDRLab's PlutoSky R2. Clocks,
 * pins and the DDR controller's settings are not here: they come with the
 * design's ps7_init.tcl (PS7_INIT), the vendor's AD936x design's until the
 * project has its own.
 *
 * The QSPI flash's clock (DC-HW-PLUTO-003), as on the AntSDR E200:
 * the reference at 150 MHz (IO PLL 1800 MHz / 12),
 * divided by 2 in the controller (baud code 0), with quad I/O reads (EBh)
 * for the W25Q256JV, mode byte 0xFF, two dummy bytes; 37.5 MHz (divided
 * by 4, baud code 1) is its safe clock (DC-ARCH-BOOT-018).
 */

#ifndef __ZYNQ_BOOT_BOARD_H__
#define __ZYNQ_BOOT_BOARD_H__

#include "xparameters.h"

/* The board in the loader's first line: its directory's name
   (DC-ARCH-BOOT-019). */
#define BOARD_NAME             "plutosky-r2"

/* Two MT41K256M16 on a 32-bit bus, 1 GiB at 0: DDR ends here. */
#define BOARD_DDR_END          0x40000000u

/* The QSPI flash's linear window: the first 16 MiB of the W25Q256JV
   (3-byte addresses). */
#define BOARD_FLASH_SIZE       0x01000000u

/* The flash's clock and read command (qspi.c): IO PLL / 12 = 150 MHz,
   then / 2 in the controller (baud code 0) = 75 MHz, the loopback clock
   off (LPBK_DLY_ADJ 0: no feedback clock); linear mode, mode bits 0xFF,
   2 dummy bytes, EBh. */
#define BOARD_QSPI_REF_DIVISOR 12u
#define BOARD_QSPI_BAUD_CODE   0u
#define BOARD_QSPI_SAFE_BAUD_CODE 1u   /* 37.5 MHz */
#define BOARD_QSPI_LPBK_DLY_ADJ 0u
#define BOARD_LQSPI_CFG        0x82FF02EBu

/* The LED the loader drives (DC-ARCH-BOOT-014): PS_LED on MIO7, the white
   LED through R78 (240 ohm) to ground, lit when the pin is high. */
#define BOARD_LED_MIO          7u
#define BOARD_LED_ACTIVE_HIGH  1

/* The console: UART1 on MIO 8-9, channel B of the DEBUG port's FT2232H,
   set up by ps7_init's peripherals table (115200 baud 8N1). */
#define BOARD_CONSOLE          XPS_UART1_BASEADDR

#endif /* __ZYNQ_BOOT_BOARD_H__ */
