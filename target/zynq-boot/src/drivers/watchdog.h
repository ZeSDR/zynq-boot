/*
 * watchdog.h: exports of watchdog.c: the system watchdog armed for the
 * kernel's start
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

#ifndef __ZYNQ_BOOT_DRIVERS_WATCHDOG_H__
#define __ZYNQ_BOOT_DRIVERS_WATCHDOG_H__

#include <stdint.h>

/* Starts the SWDT with a system reset after about seconds (at most 600),
   counted on CPU_1x. Linux's driver and daemon take it over later
   (DC-ARCH-BOOT-013). Returns the timeout set, in ms. */
uint32_t watchdog_arm(uint32_t seconds);

#endif /* __ZYNQ_BOOT_DRIVERS_WATCHDOG_H__ */
