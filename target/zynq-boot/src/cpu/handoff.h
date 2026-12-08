/*
 * handoff.h: exports of handoff.c: the jump into the Linux kernel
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

#ifndef __ZYNQ_BOOT_CPU_HANDOFF_H__
#define __ZYNQ_BOOT_CPU_HANDOFF_H__

#include <stdint.h>

/* Moves the on-chip RAM high and DDR to 0, then enters the kernel at entry
   with r0 = 0, r1 = ~0, r2 = dtb (DC-ARCH-BOOT-009). Called with the MMU
   and the data cache off, the instruction cache on. Never returns: the
   loader's own memory is gone from the low addresses afterwards. */
void handoff(uint32_t dtb, uint32_t entry) __attribute__((noreturn));

#endif /* __ZYNQ_BOOT_CPU_HANDOFF_H__ */
