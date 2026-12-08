/*
 * main.h: exports of main.c: the boot loader's sequence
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

#ifndef __ZYNQ_BOOT_BOOT_MAIN_H__
#define __ZYNQ_BOOT_BOOT_MAIN_H__

#include <stdint.h>

/* ps7_init, console, flash clock, then what the flash holds behind the
   loader: the bitstream into the PL, Linux into DDR and the hand-over to
   it. Ends in boot_idle with the loader alone in the flash, with a
   bitstream alone, on an error, and in the diagnostics build after its
   speed tests and memory test. */
void boot_main(void) __attribute__((noreturn));

#endif /* __ZYNQ_BOOT_BOOT_MAIN_H__ */
