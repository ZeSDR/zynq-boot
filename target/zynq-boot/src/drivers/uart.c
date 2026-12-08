/*
 * uart.c: the console: the board's UART (board.h), polled, and printf on
 * it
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
 * ps7_init's tables set the console's UART up (BOARD_CONSOLE, board.h):
 * its clock, its pins, 115200 baud 8N1 and transmitter and receiver on.
 * Here only the transmit FIFO is fed, '\n' as "\r\n". printf, declared as
 * the standard function in uart.h, formats with tinyprintf
 * (src/3rdparty/tinyprintf); its own printf macro is not used.
 */

#include <stdarg.h>

#include "drivers/uart.h"
#include "board.h"

#include "xuartps_hw.h"

#include "printf.h"     /* tinyprintf: tfp_format. */
#undef printf
#undef sprintf

#define CONSOLE  BOARD_CONSOLE

/* See uart.h. */
void uart_drain(void)
{
    while (!XUartPs_IsTransmitFifoEmpty(CONSOLE)
           || (XUartPs_ReadReg(CONSOLE, XUARTPS_SR_OFFSET) & XUARTPS_SR_TACTIVE))
        ;
}

/* One character, waiting while the transmit FIFO is full; '\n' becomes
   "\r\n" for the terminal. */
void uart_putc(char c)
{
    if (c == '\n')
        uart_putc('\r');
    while (XUartPs_IsTransmitFull(CONSOLE))
        ;
    XUartPs_WriteReg(CONSOLE, XUARTPS_FIFO_OFFSET, (u32)(unsigned char)c);
}

/* tinyprintf's output function, with its context pointer unused. */
static void console_putf(void *context, char c)
{
    (void)context;
    uart_putc(c);
}

/* The standard printf on the console, formatted by tinyprintf's
   tfp_format (its own tfp_printf is not used). Always returns 0: the
   number of characters is not counted. */
int printf(const char *format, ...)
{
    va_list va;

    va_start(va, format);
    tfp_format(NULL, console_putf, (char *)format, va);
    va_end(va);
    return 0;
}
