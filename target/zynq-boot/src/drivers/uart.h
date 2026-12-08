/*
 * uart.h: exports of uart.c: the console on the board's UART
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

#ifndef __ZYNQ_BOOT_DRIVERS_UART_H__
#define __ZYNQ_BOOT_DRIVERS_UART_H__

#include <inttypes.h>

/* One character, polled; '\n' as "\r\n". */
void uart_putc(char c);

/* Waits until the transmitter is empty: every character is on the wire,
   before the UART is handed to another owner. */
void uart_drain(void);

/* printf is tinyprintf's: %d %u %c %s %x %X, width, zero padding, the l
   modifier (so PRIx32 and friends work); no floating point. */
int printf(const char *format, ...) __attribute__((format(printf, 1, 2)));

#endif /* __ZYNQ_BOOT_DRIVERS_UART_H__ */
