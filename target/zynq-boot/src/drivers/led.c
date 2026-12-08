/*
 * led.c: the board's LED: off at start, lit while the PCAP's DMA moves the
 * containers, an error's number blinked at the end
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
 * The LED shows what the alive marker shows, without JTAG
 * (DC-ARCH-BOOT-014): off from the clocks on, on while the PCAP moves the
 * bitstream and linux.img, off again when the last transfer is done. So a
 * reset loop shows as the LED going on and off, again and again. An error
 * ends in its class and code blinked forever (post.h): as many 50 ms
 * flashes, one every 0.5 s, as its class, 1 s dark, as many as its code,
 * then 3 s dark. The pin is a GPIO of bank 0 (MIO 0-31); led_init makes it an
 * output itself (MIO_PIN_xx: GPIO, not tri-stated), so the LED works even
 * before ps7_init's MIO table has run. The blinks are timed by the global
 * timer (common.c), on the CPU clock the tables set: before the PLLs, they
 * are slower.
 */

#include "drivers/led.h"
#include "board.h"
#include "common/common.h"
#include "cpu/start.h"

#include "xil_io.h"
#include "xparameters.h"
#include "xgpiops_hw.h"

#define GPIO               XPS_GPIO_BASEADDR
#define LED_BIT            (1u << BOARD_LED_MIO)
#define SLCR_UNLOCK        (XPS_SYS_CTRL_BASEADDR + 0x008u)
#define SLCR_UNLOCK_KEY    0xDF0Du
#define SLCR_MIO_PIN(n)    (XPS_SYS_CTRL_BASEADDR + 0x700u + 4u * (n))
#define MIO_PIN_SELECT     0xFFu        /* L0-L3_SEL and TRI_ENABLE: GPIO, driven. */

#define FLASH_MS           50u
#define STEP_MS            500u
#define GAP_MS             1000u        /* Between class and code. */
#define PAUSE_MS           3000u

_Static_assert(BOARD_LED_MIO < 16, "the LED's MIO is in bank 0's lower half");

/* See led.h. */
void led_set(int on)
{
    int high = BOARD_LED_ACTIVE_HIGH ? on : !on;
    uint32_t level = high ? LED_BIT : 0;

    /* Bits 31:16 mask the write to the data bits 15:0 (MIO 0-15). */
    Xil_Out32(GPIO + XGPIOPS_DATA_LSW_OFFSET, (~LED_BIT << 16) | level);
}

/* See led.h. */
void led_init(void)
{
    Xil_Out32(SLCR_UNLOCK, SLCR_UNLOCK_KEY);
    Xil_Out32(SLCR_MIO_PIN(BOARD_LED_MIO), Xil_In32(SLCR_MIO_PIN(BOARD_LED_MIO)) & ~MIO_PIN_SELECT);
    led_set(0);
    Xil_Out32(GPIO + XGPIOPS_DIRM_OFFSET, Xil_In32(GPIO + XGPIOPS_DIRM_OFFSET) | LED_BIT);
    Xil_Out32(GPIO + XGPIOPS_OUTEN_OFFSET, Xil_In32(GPIO + XGPIOPS_OUTEN_OFFSET) | LED_BIT);
}

/* count flashes, one every STEP_MS. */
static void blink(uint32_t count)
{
    uint32_t i;

    for (i = 0; i < count; i++) {
        led_set(1);
        delay_ms(FLASH_MS);
        led_set(0);
        delay_ms(STEP_MS - FLASH_MS);
    }
}

/* See led.h. */
void led_blink_forever(uint32_t post)
{
    led_init();
    for (;;) {
        blink(POST_CLASS(post));
        delay_ms(GAP_MS);
        blink(POST_SUBCODE(post));
        delay_ms(PAUSE_MS);
    }
}
