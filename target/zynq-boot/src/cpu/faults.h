/*
 * faults.h: the boot loader's fault handlers, one per exception vector, and
 * the default all of them are until one is defined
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
 * faults.c defines every handler below as a weak alias of fault_default.
 * To handle one vector differently, define the function of that name (not
 * weak) in a file that includes this header: the linker then takes it over
 * the alias, and the compiler checks its signature against the declaration
 * here.
 *
 * A handler is entered in the exception's own CPU mode with the stack
 * pointer at __fault_stack_top (boot.ld), so it is plain C and may call
 * printf. vector is the exception's number (FAULT_...), lr the exception's
 * link register: the faulting instruction's address plus 4 (undefined,
 * svc, prefetch abort) or plus 8 (data abort). Handlers never return.
 */

#ifndef __ZYNQ_BOOT_CPU_FAULTS_H__
#define __ZYNQ_BOOT_CPU_FAULTS_H__

#include <stdint.h>

/* The exception vectors' numbers, as the CPU orders them (0 is reset);
   a fault's POST code is POST_CODE(POST_FAULT, vector) (post.h). */
enum fault_vector {
    FAULT_UNDEFINED      = 1,
    FAULT_SVC            = 2,
    FAULT_PREFETCH_ABORT = 3,
    FAULT_DATA_ABORT     = 4,
    FAULT_RESERVED       = 5,
    FAULT_IRQ            = 6,
    FAULT_FIQ            = 7,
};

/* The handler for every vector not overridden: records and prints the
   fault, then idles (vectors.c). */
void fault_default(uint32_t vector, uint32_t lr) __attribute__((noreturn));

/* One per fault vector; weak aliases of fault_default until defined. */

void fault_undefined(uint32_t vector, uint32_t lr) __attribute__((noreturn));
void fault_svc(uint32_t vector, uint32_t lr) __attribute__((noreturn));
void fault_prefetch_abort(uint32_t vector, uint32_t lr) __attribute__((noreturn));
void fault_data_abort(uint32_t vector, uint32_t lr) __attribute__((noreturn));
void fault_reserved(uint32_t vector, uint32_t lr) __attribute__((noreturn));
void fault_irq(uint32_t vector, uint32_t lr) __attribute__((noreturn));
void fault_fiq(uint32_t vector, uint32_t lr) __attribute__((noreturn));

#endif /* __ZYNQ_BOOT_CPU_FAULTS_H__ */
