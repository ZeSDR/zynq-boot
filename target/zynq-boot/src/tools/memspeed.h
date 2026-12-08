/*
 * memspeed.h: exports of memspeed.c: DDR and flash speed tests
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

#ifndef __ZYNQ_BOOT_TOOLS_MEMSPEED_H__
#define __ZYNQ_BOOT_TOOLS_MEMSPEED_H__

#include <stdint.h>

/* Write and read speed over size bytes of DDR from start, printed with
   label. */
void memspeed(const char *label, uint32_t start, uint32_t size);

/* Read speed of the QSPI flash's linear window over size bytes from
   offset, with the controller's settings and a checksum. */
void flashspeed(const char *label, uint32_t offset, uint32_t size);

#endif /* __ZYNQ_BOOT_TOOLS_MEMSPEED_H__ */
