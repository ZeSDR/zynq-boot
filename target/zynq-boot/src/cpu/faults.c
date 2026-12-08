/*
 * faults.c: the fault handlers: the default, and the seven weak aliases
 * the vector entries call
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
 * The vector entries (vectors.c) run in the exception's mode, set the
 * shared fault stack and call the handler of their vector with the vector
 * number and the exception's lr (faults.h). Here every handler is the
 * default, until a file of its own defines one by name.
 */

#include "common/common.h"
#include "cpu/faults.h"
#include "cpu/start.h"
#include "drivers/uart.h"

static const char *const names[] = {
    [FAULT_UNDEFINED]      = "undefined instruction",
    [FAULT_SVC]            = "svc",
    [FAULT_PREFETCH_ABORT] = "prefetch abort",
    [FAULT_DATA_ABORT]     = "data abort",
    [FAULT_RESERVED]       = "reserved vector",
    [FAULT_IRQ]            = "irq",
    [FAULT_FIQ]            = "fiq",
};

/*
 * Records vector and lr in the alive marker and, once the console is up,
 * prints them with the abort registers (DFSR, DFAR, IFSR, IFAR). printf
 * needs a stack: it works here only because the fault entry set the fault
 * stack (1 KB) first; the exception mode's own stack pointer is not set.
 */
__attribute__((weak))
void fault_default(uint32_t vector, uint32_t lr)
{
    uint32_t was = boot_alive.post;

    boot_alive.detail = lr;
    boot_alive.post = post_error(POST_CODE(POST_FAULT, vector));
    if (POST_CLASS(was) == POST_STEP && was >= POST_CONSOLE)
        printf("\n!fault: %s, lr %08" PRIx32 ", DFSR %08" PRIx32 " DFAR %08" PRIx32
               " IFSR %08" PRIx32 " IFAR %08" PRIx32 "\n",
               vector < sizeof names / sizeof names[0] ? names[vector] : "?", lr,
               __arm_mrc(15, 0, 5, 0, 0), __arm_mrc(15, 0, 6, 0, 0),
               __arm_mrc(15, 0, 5, 0, 1), __arm_mrc(15, 0, 6, 0, 2));
    boot_idle(POST_CODE(POST_FAULT, vector));
}

/*
 * The handlers the fault entries call: weak aliases of fault_default. To
 * handle a vector differently, define the function of that name (not weak)
 * in another source file that includes faults.h; the linker takes it over
 * the alias, and the compiler checks its signature. It must not return.
 * Overriding fault_default itself does not move the aliases.
 */
#define FAULT_ALIAS __attribute__((weak, alias("fault_default")))

void fault_undefined(uint32_t vector, uint32_t lr)      FAULT_ALIAS;
void fault_svc(uint32_t vector, uint32_t lr)            FAULT_ALIAS;
void fault_prefetch_abort(uint32_t vector, uint32_t lr) FAULT_ALIAS;
void fault_data_abort(uint32_t vector, uint32_t lr)     FAULT_ALIAS;
void fault_reserved(uint32_t vector, uint32_t lr)       FAULT_ALIAS;
void fault_irq(uint32_t vector, uint32_t lr)            FAULT_ALIAS;
void fault_fiq(uint32_t vector, uint32_t lr)            FAULT_ALIAS;
