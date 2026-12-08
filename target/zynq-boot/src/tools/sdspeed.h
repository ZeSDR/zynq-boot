/*
 * sdspeed.h: exports of sdspeed.c: the card's read speed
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

#ifndef __ZYNQ_BOOT_TOOLS_SDSPEED_H__
#define __ZYNQ_BOOT_TOOLS_SDSPEED_H__

#include <stdint.h>

/* Booted from a card: BOOT.BIN read whole into DDR at dest, at most size
   bytes of it, at the card's fastest clock and at default speed's, each
   read timed and checksummed. */
void sdspeed(uintptr_t dest, uint32_t size);

#endif /* __ZYNQ_BOOT_TOOLS_SDSPEED_H__ */
