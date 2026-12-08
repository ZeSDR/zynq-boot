/*
 * watchdog.c: the system watchdog (SWDT), armed before the handoff so that
 * a crash in the kernel's start resets the board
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
 * UG585 8.4 and B.31 (DC-HW-ZYNQ-008): a 24-bit down counter, loaded with
 * CCR[CRV] in its upper 12 bits and ones below, clocked by CPU_1x (SLCR
 * WDT_CLK_SEL 0, its reset value) through a prescaler; at zero it resets
 * the system (ZMR[RSTEN]). Each register takes a key in every write. At
 * 4096 the counter covers up to about 600 s at 111 MHz. CPU_1x is the CPU
 * clock divided by 6 (6:2:1, SLCR CLK_621_TRUE set) or by 4. The counter
 * halts while a CPU is halted for debug, so JTAG work does not trip it.
 * The reset pulse is the longest, 16 cycles of the counter's clock
 * (ZMR[RSTLN] 3, as Linux's driver sets it; DC-HW-ZYNQ-008).
 */

#include "drivers/watchdog.h"
#include "drivers/ps7.h"

#include "xil_io.h"
#include "xparameters.h"
#include "xwdtps_hw.h"

#define SWDT               XPS_WDT_BASEADDR
#define SLCR_CLK_621_TRUE  (XPS_SYS_CTRL_BASEADDR + 0x1C4u)    /* bit 0 */
#define PRESCALE           4096u
#define CRV_MAX            0xFFFu
#define RSTLN_16           3u           /* ZMR[RSTLN]: a 16-cycle pulse. */

/* See watchdog.h. */
uint32_t watchdog_arm(uint32_t seconds)
{
    uint32_t cpu_1x = ps7_cpu_hz() / ((Xil_In32(SLCR_CLK_621_TRUE) & 1) ? 6 : 4);
    uint32_t per_second = cpu_1x / PRESCALE;          /* counter ticks, about 27,000 */
    uint32_t crv = per_second * seconds >> 12;        /* fits 32 bits up to 600 s */
    uint32_t count;

    if (crv > CRV_MAX)
        crv = CRV_MAX;
    /* Off while it is set up, then counter, restart, and on with reset. */
    Xil_Out32(SWDT + XWDTPS_ZMR_OFFSET, XWDTPS_ZMR_ZKEY_VAL);
    Xil_Out32(SWDT + XWDTPS_CCR_OFFSET, XWDTPS_CCR_CKEY_VAL | crv << XWDTPS_CCR_CRV_SHIFT
                                        | XWDTPS_CCR_PSCALE_4096);
    Xil_Out32(SWDT + XWDTPS_RESTART_OFFSET, XWDTPS_RESTART_KEY_VAL);
    Xil_Out32(SWDT + XWDTPS_ZMR_OFFSET, XWDTPS_ZMR_ZKEY_VAL | XWDTPS_ZMR_RSTEN_MASK
                                        | RSTLN_16 << XWDTPS_ZMR_RSTLN_SHIFT
                                        | XWDTPS_ZMR_WDEN_MASK);
    count = crv << 12 | 0xFFFu;
    return count / per_second * 1000 + count % per_second * 1000 / per_second;
}
