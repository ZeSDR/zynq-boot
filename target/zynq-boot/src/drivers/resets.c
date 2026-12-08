/*
 * resets.c: the reason of the last reset, read and cleared; the boot's
 * flag in REBOOT_STATE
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
 * slcr.REBOOT_STATUS gathers the reasons of every reset since the last
 * power-on (DC-HW-ZYNQ-008): read alone, it would name the watchdog in
 * every boot after one of its resets. The loader takes it once per boot.
 * Linux keeps its processors' states in bits 31:30 and clears 27:24 at its
 * restart; bit 28 is the loader's. RESET_BOOTING,
 * still set when the loader takes the register, names a boot that did not
 * finish, whatever reset ended it (DC-ARCH-BOOT-018).
 */

#include "drivers/resets.h"

#include "xil_io.h"
#include "xparameters.h"

#define SLCR_UNLOCK         (XPS_SYS_CTRL_BASEADDR + 0x008u)
#define SLCR_LOCK           (XPS_SYS_CTRL_BASEADDR + 0x004u)
#define SLCR_REBOOT_STATUS  (XPS_SYS_CTRL_BASEADDR + 0x258u)
#define REBOOT_STATE_MASK   0xFF000000u

/* REBOOT_STATUS written, the SLCR unlocked for it. */
static void reboot_status_write(uint32_t value)
{
    Xil_Out32(SLCR_UNLOCK, 0xDF0Du);
    Xil_Out32(SLCR_REBOOT_STATUS, value);
    Xil_Out32(SLCR_LOCK, 0x767Bu);
}

/* See resets.h. */
uint32_t reset_reason_take(void)
{
    uint32_t status = Xil_In32(SLCR_REBOOT_STATUS);

    reboot_status_write(status & REBOOT_STATE_MASK & ~RESET_BOOTING);
    return status;
}

/* See resets.h. */
void reset_booting_set(void)
{
    reboot_status_write(Xil_In32(SLCR_REBOOT_STATUS) | RESET_BOOTING);
}
