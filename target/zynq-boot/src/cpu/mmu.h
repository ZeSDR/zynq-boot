/*
 * mmu.h: exports of mmu.c: MMU and caches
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

#ifndef __ZYNQ_BOOT_CPU_MMU_H__
#define __ZYNQ_BOOT_CPU_MMU_H__


/* A flat translation table, the MMU, the L2 cache and the L1 data cache
   on, with their prefetchers. */
void mmu_on(void);

/* The data caches (L1, and L2 when on) written back to memory and
   emptied; a no-op while they are off. */
void dcache_flush(void);

#endif /* __ZYNQ_BOOT_CPU_MMU_H__ */
