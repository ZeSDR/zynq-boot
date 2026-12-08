/*
 * memtest.h: exports of memtest.c: the DDR memory test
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

#ifndef __ZYNQ_BOOT_TOOLS_MEMTEST_H__
#define __ZYNQ_BOOT_TOOLS_MEMTEST_H__

#include <stdint.h>

/* Every word from start to end (exclusive), progress per block (a power
   of two); 0 if all were right, -1 at the first wrong word. */
int memtest(uint32_t start, uint32_t end, uint32_t block);

#endif /* __ZYNQ_BOOT_TOOLS_MEMTEST_H__ */
