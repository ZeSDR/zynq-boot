/*
 * resets.h: exports of resets.c: the reason of the last reset, read and
 * cleared; the boot's flag in REBOOT_STATE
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

#ifndef __ZYNQ_BOOT_DRIVERS_RESETS_H__
#define __ZYNQ_BOOT_DRIVERS_RESETS_H__

#include <stdint.h>

/* REBOOT_STATUS's reasons (UG585 B.28, DC-HW-ZYNQ-008). */
#define RESET_POR     (1u << 22)        /* power-on */
#define RESET_SLC     (1u << 19)        /* software: the SLCR, JTAG's reset */
#define RESET_SWDT    (1u << 16)        /* the system watchdog */

/* REBOOT_STATE's flag of a boot under way (DC-ARCH-BOOT-018): set by the
   loader at the hand-over, cleared by the system once its boot is done.
   Bit 28: Linux keeps its processors' states in 31:30 and clears 27:24
   at its restart. */
#define RESET_BOOTING (1u << 28)

/* REBOOT_STATUS as it was, its reasons and the BootROM's error code then
   cleared, as they gather until a power-on, and RESET_BOOTING with them;
   the rest of the top byte, REBOOT_STATE, kept. */
uint32_t reset_reason_take(void);

/* RESET_BOOTING set: the system's boot begins. */
void reset_booting_set(void);

#endif /* __ZYNQ_BOOT_DRIVERS_RESETS_H__ */
