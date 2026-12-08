/*
 * common.c: functions every part of the boot loader shares: the global
 * timer, read and waited on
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
 * The global timer of the Cortex-A9 MPCore (64 bits, half the CPU clock)
 * is the loader's one clock: ps7_init's delays, the PCAP's timeouts, the
 * LED's blinks, the speed tests and the boot's timestamps. The BootROM may
 * leave it stopped; it is started when first used and never reset, so its
 * count runs on from there and every interval is a difference of two
 * readings. Its low 32 bits wrap after about 12 s at 333 MHz, longer than
 * any single wait or measurement here. Its rate is the CPU clock the
 * ps7_init tables set; before the PLL table has run, the CPU is slower and
 * the conversions to time are off.
 */

#include "common/common.h"
#include "drivers/ps7.h"

#include "xil_io.h"
#include "xparameters.h"
#include "xtime_l.h"

#define GTIMER   GLOBAL_TMR_BASEADDR

/* See common.h. */
uint32_t timer_now(void)
{
    if ((Xil_In32(GTIMER + GTIMER_CONTROL_OFFSET) & 1) == 0)
        Xil_Out32(GTIMER + GTIMER_CONTROL_OFFSET, 1);
    return Xil_In32(GTIMER + GTIMER_COUNTER_LOWER_OFFSET);
}

/* See common.h. */
uint32_t timer_hz(void)
{
    return ps7_cpu_hz() / 2;
}

/* See common.h. */
uint32_t timer_ticks(uint32_t ms)
{
    return timer_hz() / 1000 * ms;
}

/* See common.h. */
uint32_t timer_ms(uint32_t ticks)
{
    return ticks / (timer_hz() / 1000);
}

/* See common.h. */
uint32_t timer_us(uint32_t ticks)
{
    return ticks / (timer_hz() / 1000000);
}

/* See common.h. */
void delay_ticks(uint32_t ticks)
{
    uint32_t start = timer_now();

    while (timer_now() - start < ticks)
        ;
}

/* See common.h. */
void delay_ms(uint32_t ms)
{
    delay_ticks(timer_ticks(ms));
}
