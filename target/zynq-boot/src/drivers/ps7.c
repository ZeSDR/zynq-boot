/*
 * ps7.c: runs the ps7_init tables generated from the build's ps7_init.tcl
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
 * The same register operations Vivado's ps7_init.tcl performs over JTAG
 * (run by a JTAG tool), in the same order, as rows of a table. Polls give
 * up after POLL_LIMIT reads, as the Tcl script's own mask_poll does after
 * 100 million; the alive marker then names the table and row.
 */

#include "drivers/ps7.h"
#include "common/common.h"
#include "cpu/start.h"

#include "xil_io.h"
#include "xparameters.h"
#include "xdevcfg_hw.h"

/*
 * A table is an array of struct ps7_op, ended by PS7_END; the generated
 * ps7_init_data.h writes its rows with the macros below, one per command
 * of Vivado's script. Every row has the same four words, so the runner is
 * one loop over the table; a write is a masked write with every bit in
 * the mask.
 */
enum ps7_opcode {
    PS7_OP_END        = 0,  /* End of the table. */
    PS7_OP_WRITE      = 1,  /* *address = value (Tcl: mwr). */
    PS7_OP_MASK_WRITE = 2,  /* Bits of mask set to those of value. */
    PS7_OP_MASK_POLL  = 3,  /* Wait until *address & mask is not 0. */
    PS7_OP_DELAY      = 4,  /* Wait value ticks of the global timer. */
};

/* One row: what to do (PS7_OP_...), on which register, with which bits,
   and the value (for a delay: the number of global timer ticks). */
struct ps7_op {
    uint32_t opcode;
    uint32_t address;
    uint32_t mask;
    uint32_t value;
};

#define PS7_WRITE(address, value)            { PS7_OP_WRITE, (address), 0xFFFFFFFFu, (value) }
#define PS7_MASK_WRITE(address, mask, value) { PS7_OP_MASK_WRITE, (address), (mask), (value) }
#define PS7_MASK_POLL(address, mask)         { PS7_OP_MASK_POLL, (address), (mask), 0 }
#define PS7_DELAY(address, ticks)            { PS7_OP_DELAY, (address), 0, (ticks) }
#define PS7_END                              { PS7_OP_END, 0, 0, 0 }

#include "ps7_init_data.h"   /* Generated into the build directory. */

#define POLL_LIMIT  100000000u

/* ps7_init.tcl's ps_version: the PS version in devcfg's MCTRL[31:28];
   0 is silicon 1.0, 1 is 2.0, anything above 3.0 (its else branch). */
int ps7_silicon_supported(void)
{
    uint32_t mctrl = Xil_In32(XPS_DEV_CFG_APB_BASEADDR + XDCFG_MCTRL_OFFSET);

    return ((mctrl & XDCFG_MCTRL_PCAP_PS_VERSION_MASK) >> XDCFG_MCTRL_PCAP_PS_VERSION_SHIFT) >= 2;
}

uint32_t ps7_cpu_hz(void)
{
    return PS7_APU_FREQ_HZ;
}

/* The generated tables, by their number in the alive marker. */
static const struct ps7_op *const tables[] = {
    [PS7_TABLE_MIO]         = ps7_mio_init,
    [PS7_TABLE_PLL]         = ps7_pll_init,
    [PS7_TABLE_CLOCK]       = ps7_clock_init,
    [PS7_TABLE_DDR]         = ps7_ddr_init,
    [PS7_TABLE_PERIPHERALS] = ps7_peripherals_init,
    [PS7_TABLE_POST_CONFIG] = ps7_post_config_init,
};

/* See ps7.h. A masked write reads the register, replaces the bits of the
   mask and writes it back, as the Tcl script's mask_write does. */
int ps7_run(enum ps7_table table)
{
    const struct ps7_op *op = tables[table];
    uint32_t row, n;

    boot_alive.table = table;
    for (row = 0; op->opcode != PS7_OP_END; op++, row++) {
        boot_alive.row = row;
        switch (op->opcode) {
        case PS7_OP_WRITE:
            Xil_Out32(op->address, op->value);
            break;
        case PS7_OP_MASK_WRITE:
            Xil_Out32(op->address, (Xil_In32(op->address) & ~op->mask) | (op->value & op->mask));
            break;
        case PS7_OP_MASK_POLL:
            for (n = 0; !(Xil_In32(op->address) & op->mask); n++)
                if (n == POLL_LIMIT)
                    return -1;
            break;
        case PS7_OP_DELAY:
            delay_ticks(op->value);
            break;
        default:
            return -1;
        }
    }
    return 0;
}
