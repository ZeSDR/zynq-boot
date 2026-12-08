/*
 * ps7.h: exports of ps7.c: running the ps7_init tables, the table numbers,
 * the PS's silicon version and CPU clock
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

/*
 * Exports of ps7.c, which runs the tables tcl/ps7_init_to_c.tcl
 * generates from Vivado's ps7_init.tcl; their row format is in ps7.c.
 */

#ifndef __ZYNQ_BOOT_DRIVERS_PS7_H__
#define __ZYNQ_BOOT_DRIVERS_PS7_H__

#include <stdint.h>

/* Table numbers in the alive marker, in ps7_init's order. */
enum ps7_table {
    PS7_TABLE_MIO         = 1,
    PS7_TABLE_PLL         = 2,
    PS7_TABLE_CLOCK       = 3,
    PS7_TABLE_DDR         = 4,
    PS7_TABLE_PERIPHERALS = 5,
    PS7_TABLE_POST_CONFIG = 6,      /* Once the PL is configured. */
};

/* Non-zero if the PS is silicon 3.0 or later, which the tables are for
   (ps7_init's 3.0 sections; it would take its 1.0 or 2.0 branch else). */
int ps7_silicon_supported(void);

/* The CPU clock the tables set, in Hz (Vivado's APU_FREQ). */
uint32_t ps7_cpu_hz(void);

/* Performs the rows of one table in order and records table and row in
   the alive marker as it goes. Returns 0 at the table's end, -1 when a
   poll gave up (the marker then holds its row) or a row is unknown. */
int ps7_run(enum ps7_table table);

#endif /* __ZYNQ_BOOT_DRIVERS_PS7_H__ */
