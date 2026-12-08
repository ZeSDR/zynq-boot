/*
 * qspi.h: exports of qspi.c: the QSPI flash's linear window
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

#ifndef __ZYNQ_BOOT_DRIVERS_QSPI_H__
#define __ZYNQ_BOOT_DRIVERS_QSPI_H__

/* The linear window: the flash read as memory, from its offset 0. */
#define QSPI_WINDOW  0xFC000000u

/* The linear window at the board's clock with its read command (board.h),
   or, with safe, at its safe clock. */
void qspi_setup(int safe);

/* The safe clock from here on: non-zero if the clock was faster. */
int qspi_fall_back(void);

#endif /* __ZYNQ_BOOT_DRIVERS_QSPI_H__ */
