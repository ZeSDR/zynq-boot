/*
 * common.h: definitions shared by every file of the boot loader: struct
 * layout, CP15 barriers, the linker script's symbols, the global timer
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
 * Only definitions here: types, macros, the symbols boot.ld defines. A
 * function or variable a .c file exports is declared in that file's own
 * header (start.h, uart.h, ...).
 */

#ifndef __ZYNQ_BOOT_COMMON_COMMON_H__
#define __ZYNQ_BOOT_COMMON_COMMON_H__

#include <arm_acle.h>
#include <inttypes.h>
#include <stdint.h>

/* No padding between a struct's fields, for layouts fixed by hardware or
   a file format (the boot header, the alive marker), and the struct on a
   word boundary. Packed alone would leave it byte aligned, and with
   -mno-unaligned-access GCC would read and write its fields byte by byte;
   aligned to 4, its 32-bit fields are accessed as single words. */
#define PACKED32  __attribute__((packed, aligned(4)))

/* Frequencies' units. */
#define HZ_PER_KHZ  1000u
#define HZ_PER_MHZ  1000000u

/* Barriers as CP15 operations (GCC's ACLE has no __dsb/__isb for ARM),
   which the Cortex-A9 still provides: DSB waits for all memory accesses,
   ISB refetches the instructions after a change of CP15 state. */
#define CP15_DSB()  __arm_mcr(15, 0, 0, 7, 10, 4)
#define CP15_ISB()  __arm_mcr(15, 0, 0, 7, 5, 4)

/* Symbols of boot.ld: addresses only, word aligned. __data_load is where
   the BootROM put .data's initial values, __data_start/__data_end where
   .data runs; the stacks grow down from their top. */
extern uint32_t __data_start[], __data_end[], __data_load[];
extern uint32_t __bss_start[], __bss_end[];
extern uint32_t __stack_bottom[], __stack_top[];
extern uint32_t __fault_stack_top[];

/* The global timer (common.c): half the CPU clock, started when first
   used, never reset; intervals are differences of timer_now() readings,
   valid up to about 12 s. */
uint32_t timer_now(void);               /* Its low 32 bits. */
uint32_t timer_hz(void);                /* Its rate. */
uint32_t timer_ticks(uint32_t ms);      /* ms as ticks. */
uint32_t timer_ms(uint32_t ticks);      /* ticks as ms. */
uint32_t timer_us(uint32_t ticks);      /* ticks as us. */
void delay_ticks(uint32_t ticks);
void delay_ms(uint32_t ms);

#endif /* __ZYNQ_BOOT_COMMON_COMMON_H__ */
