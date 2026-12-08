/*
 * vectors.c: the boot loader's way in: the Cortex-A9's exception vector
 * table at address 0, the entries that set the stack pointers, and the
 * default fault handler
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
 * The vector table at 0 and the entries it branches to. They set a stack
 * pointer, which C cannot do, so they are inline assembly in naked
 * functions. Each exception mode has its own stack pointer: reset_entry
 * sets the main stack and goes to boot_start; each fault entry sets the
 * shared fault stack and calls its handler (faults.h, faults.c) with the
 * vector and lr. The loader enables no interrupts, so every vector but
 * reset is a fault. The entries are static: only the table's assembly
 * here refers to them ("used" keeps them, since C does not).
 */

#include "cpu/vectors.h"
#include "cpu/faults.h"

/* The vector table, at 0 (boot.ld keeps .vectors first): one branch per
   vector, in the order the CPU defines. */
__attribute__((naked, section(".vectors"), used))
void boot_vectors(void)
{
    __asm__ volatile(
        "b reset_entry\n\t"             /* 0x00 reset */
        "b fault_entry_undefined\n\t"   /* 0x04 undefined instruction */
        "b fault_entry_svc\n\t"         /* 0x08 svc */
        "b fault_entry_prefetch\n\t"    /* 0x0C prefetch abort */
        "b fault_entry_data\n\t"        /* 0x10 data abort */
        "b fault_entry_reserved\n\t"    /* 0x14 reserved */
        "b fault_entry_irq\n\t"         /* 0x18 irq */
        "b fault_entry_fiq\n\t"         /* 0x1C fiq */
    );
}

/* Reset: the main stack, NEON on, then C. */
__attribute__((naked, noreturn, used))
static void reset_entry(void)
{
    __asm__ volatile(
        "movw sp, #:lower16:__stack_top\n\t"
        "movt sp, #:upper16:__stack_top\n\t"
        /* NEON and VFP on, before any compiled code may use them: full
           access to coprocessors 10 and 11 (CPACR), then FPEXC.EN, as a
           coprocessor write, since this file is built without an FPU. */
        "mrc p15, 0, r0, c1, c0, 2\n\t"
        "orr r0, r0, #(0xF << 20)\n\t"
        "mcr p15, 0, r0, c1, c0, 2\n\t"
        "isb\n\t"
        "mov r0, #(1 << 30)\n\t"
        "mcr p10, 7, r0, c8, c0, 0\n\t"   /* vmsr fpexc, r0 */
        "b boot_start\n\t"
    );
}

/* A fault: its vector and lr as arguments, the fault stack, its handler. */
#define FAULT_ENTRY(entry, vector, handler)                      \
    __attribute__((naked, noreturn, used))                       \
    static void entry(void)                                      \
    {                                                            \
        __asm__ volatile(                                        \
            "mov r0, #" #vector "\n\t"                           \
            "mov r1, lr\n\t"                                     \
            "movw sp, #:lower16:__fault_stack_top\n\t"           \
            "movt sp, #:upper16:__fault_stack_top\n\t"           \
            "b " #handler "\n\t"                                 \
        );                                                       \
    }

FAULT_ENTRY(fault_entry_undefined, 1, fault_undefined)
FAULT_ENTRY(fault_entry_svc,       2, fault_svc)
FAULT_ENTRY(fault_entry_prefetch,  3, fault_prefetch_abort)
FAULT_ENTRY(fault_entry_data,      4, fault_data_abort)
FAULT_ENTRY(fault_entry_reserved,  5, fault_reserved)
FAULT_ENTRY(fault_entry_irq,       6, fault_irq)
FAULT_ENTRY(fault_entry_fiq,       7, fault_fiq)

_Static_assert(FAULT_UNDEFINED == 1 && FAULT_SVC == 2 && FAULT_PREFETCH_ABORT == 3 &&
               FAULT_DATA_ABORT == 4 && FAULT_RESERVED == 5 && FAULT_IRQ == 6 && FAULT_FIQ == 7,
               "the fault entries' vector numbers must match faults.h");
