/*
 * post.h: the POST codes' layout, namespaced by the module they come from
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

#ifndef __ZYNQ_BOOT_COMMON_POST_H__
#define __ZYNQ_BOOT_COMMON_POST_H__

#include <stdint.h>

/*
 * A POST code is 16 bits (DC-ARCH-BOOT-015): the class in bits 15:8, the
 * module the code belongs to, and the code within that class in bits 7:0.
 * Class 0 are the boot's steps (start.h); every other class is one
 * module's errors, defined in that module's header, so that no code means
 * two things. Both halves are masked to their 8 bits, so neither can spill
 * into the other. A function that fails returns its module's code, and its
 * callers pass it on unchanged. Plain C, no hardware: the offline tests
 * build modules on the host with it.
 */
#define POST_FIELD            0xFFu    /* Each half: 8 bits. */
#define POST_CODE(cls, code)  ((((uint32_t)(cls) & POST_FIELD) << 8) \
                               | ((uint32_t)(code) & POST_FIELD))
#define POST_CLASS(post)      ((((uint32_t)(post)) >> 8) & POST_FIELD)
#define POST_SUBCODE(post)    (((uint32_t)(post)) & POST_FIELD)

enum post_class {
    POST_STEP    = 0,           /* The boot's steps, no error. */
    POST_FAULT   = 1,           /* faults.h: the vector. */
    POST_BOOT    = 2,           /* start.h: the loader itself. */
    POST_PS7     = 3,           /* start.h: ps7_init's tables. */
    POST_MEMTEST = 4,           /* start.h: the memory test. */
    POST_IMAGE   = 5,           /* image.h: the partition tables. */
    POST_PCAP    = 6,           /* pcap.h: the PCAP and its DMA. */
    POST_SD      = 7,           /* sd.h: the SD controller and the card. */
    POST_FAT     = 8,           /* fat.h: BOOT.BIN on the card. */
};

#endif /* __ZYNQ_BOOT_COMMON_POST_H__ */
