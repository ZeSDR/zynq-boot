/*
 * led.h: exports of led.c: the board's LED, lit during the PCAP transfers
 * and blinking an error's number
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

#ifndef __ZYNQ_BOOT_DRIVERS_LED_H__
#define __ZYNQ_BOOT_DRIVERS_LED_H__

#include <stdint.h>

/* The LED's pin as a GPIO output, the LED off. */
void led_init(void);

/* The LED on (non-zero) or off. */
void led_set(int on);

/* Blinks an error POST code forever (post.h, DC-ARCH-BOOT-014): its
   class as 50 ms flashes every 0.5 s, 1 s dark, its code the same way,
   then 3 s dark. */
void led_blink_forever(uint32_t post) __attribute__((noreturn));

#endif /* __ZYNQ_BOOT_DRIVERS_LED_H__ */
