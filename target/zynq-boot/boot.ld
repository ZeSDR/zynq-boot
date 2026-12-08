/*
 * boot.ld: linker script of the boot loader: its memory map in the Zynq's
 * on-chip RAM, and the flash image with the BootROM's header in front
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
 * The BootROM reads the boot header at flash offset 0, copies "length of
 * image" bytes from flash offset 0xAC0 to on-chip RAM at 0 and jumps to 0
 * (UG585 6.3.2, Table 6-5). The image is everything it copies: vectors,
 * code, constants and the initial values of .data, at most 64 KB. .data
 * itself lives above, in RAM, and is copied there by the start code; .bss
 * follows it. The stacks and the alive marker take the top of the 192 KB
 * the BootROM leaves at 0 (OCM_CFG 0x18).
 *
 *   0x0000_0000  IMAGE  vectors, .text, .rodata, .data's initial values
 *   0x0001_0000  RAM    .data, .bss, ...
 *   0x0002_DBF0         fault stack, 1 KB, for the fault handlers
 *   0x0002_DFF0         stack, 8 KB, growing down from __stack_top
 *   0x0002_FFF0         alive marker (16 bytes, boot_alive): a fixed
 *                       address, read over JTAG whatever the layout
 *   0x0003_0000         end of the low on-chip RAM
 *
 * The flash image (objcopy -O binary) is laid out at load addresses in the
 * QSPI's linear window: the boot header (src/boot/boot_header.c) at
 * 0xFC00_0000, the image from 0xFC00_0AC0. Every function and variable is a
 * section of its own (-ffunction-sections, -fdata-sections), so --gc-sections
 * drops what nothing uses; the vector table, the root of everything used, is
 * kept.
 */

OUTPUT_FORMAT("elf32-littlearm")
OUTPUT_ARCH(arm)
ENTRY(boot_vectors)

MEMORY
{
    FLASH (r)   : ORIGIN = 0xFC000000, LENGTH = 16M     /* Load addresses. */
    IMAGE (rx)  : ORIGIN = 0x00000000, LENGTH = 64K     /* What the BootROM copies. */
    RAM   (rw)  : ORIGIN = 0x00010000, LENGTH = 128K    /* Rest of the low OCM. */
}

HEADER_SIZE      = 0xAC0;  /* Boot header with the partition tables; the image
                              follows (source offset). */
IMAGE_HEADERS    = 0x900;  /* The tables' places (src/boot/boot_header.c). */
PARTITION_HEADERS = 0x9C0;
ALIVE_ADDR       = 0x0002FFF0;  /* The alive marker, fixed: the last 16 */
ALIVE_SIZE       = 16;          /* bytes of the low on-chip RAM. */
STACK_SIZE       = 8K;
FAULT_STACK_SIZE = 1K;     /* Shared by the fault handlers. */

SECTIONS
{
    /* The BootROM header (src/boot/boot_header.c); only in the flash image. */
    .boot_header : {
        KEEP(*(.boot_header))
    } > FLASH

    /* Code and constants, the vector table first, at 0. */
    .text : {
        KEEP(*(.vectors))
        *(.text .text.*)
        *(.rodata .rodata.*)
        *(.glue_7 .glue_7t .vfp11_veneer .v4_bx)
        . = ALIGN(4);
    } > IMAGE AT > FLASH

    /* Initialised data: runs in RAM, its initial values follow .text in
       the image; the start code copies them from __data_load. */
    .data : {
        . = ALIGN(4);
        __data_start = .;
        *(.data .data.*)
        . = ALIGN(4);
        __data_end = .;
    } > RAM AT > FLASH

    __data_load  = ADDR(.text) + (LOADADDR(.data) - LOADADDR(.text));
    __image_size = LOADADDR(.data) + SIZEOF(.data) - LOADADDR(.text);
    __image_end  = ADDR(.text) + __image_size;

    /* Zero-initialised data, cleared by the start code. */
    .bss (NOLOAD) : {
        . = ALIGN(4);
        __bss_start = .;
        *(.bss .bss.*)
        *(COMMON)
        . = ALIGN(4);
        __bss_end = .;
    } > RAM

    /* The stack all fault handlers share (vectors.c), below the main
       stack, which ends at the alive marker. */
    .fault_stack (ALIVE_ADDR - STACK_SIZE - FAULT_STACK_SIZE) (NOLOAD) : {
        __fault_stack_bottom = .;
        . += FAULT_STACK_SIZE;
        __fault_stack_top = .;
    } > RAM

    .stack (NOLOAD) : {
        __stack_bottom = .;
        . += STACK_SIZE;
        __stack_top = .;
    } > RAM

    /* The alive marker at its fixed address (start.h). */
    .alive ALIVE_ADDR (NOLOAD) : {
        KEEP(*(.alive))
        . = ALIVE_SIZE;
    } > RAM

    /* The header's checksum (UG585: the inverted sum of its words 0x020-
       0x044), for src/boot/boot_header.c, which holds the same values: width
       detection, "XLNX", not encrypted, user 0, source offset, length,
       reserved, start of execution, total length, reserved. The offline
       test checks it against the built image. */
    __header_checksum = ~(0xAA995566 + 0x584C4E58 + 0 + 0 + HEADER_SIZE +
                          __image_size + 0 + ADDR(.text) + __image_size + 0)
                        & 0xFFFFFFFF;

    /* zynq-boot's own partition header (src/boot/boot_header.c): the inverted
       sum of its words: three lengths, load and entry (ADDR(.text)), the
       data offset, the attributes (PS), one section, its image header. */
    __image_words = __image_size / 4;
    __fsbl_partition_checksum = ~(3 * __image_words + 2 * ADDR(.text) + HEADER_SIZE / 4 +
                                  0x10 + 1 + IMAGE_HEADERS / 4) & 0xFFFFFFFF;

    ASSERT(SIZEOF(.boot_header) == HEADER_SIZE, "boot header is not 0xAC0 bytes")
    ASSERT(__image_size % 4 == 0, "the image is not whole words")
    ASSERT(ADDR(.text) == ORIGIN(IMAGE), "the image does not start at 0")
    ASSERT(__image_end <= ORIGIN(IMAGE) + LENGTH(IMAGE), "boot image larger than 64 KB")
    ASSERT(__bss_end <= ADDR(.fault_stack), "data and .bss reach into the fault stack")
    ASSERT(__fault_stack_top == __stack_bottom, "fault stack not right below the stack")
    ASSERT(__stack_top == ALIVE_ADDR, "stack not right below the alive marker")
    ASSERT(ADDR(.alive) == ALIVE_ADDR, "alive marker not at its fixed address")
    ASSERT(SIZEOF(.alive) == ALIVE_SIZE, "struct boot_alive is not 16 bytes")
    ASSERT(ALIVE_ADDR + ALIVE_SIZE == ORIGIN(RAM) + LENGTH(RAM), "alive marker not at the end of RAM")

    /* Not loaded: attributes, compiler notes, debug information (libgcc
       has some; -g would add ours). */
    .ARM.attributes 0  : { KEEP(*(.ARM.attributes)) }
    .comment 0         : { *(.comment) }
    .debug_info 0      : { *(.debug_info) }
    .debug_abbrev 0    : { *(.debug_abbrev) }
    .debug_aranges 0   : { *(.debug_aranges) }
    .debug_frame 0     : { *(.debug_frame) }
    .debug_line 0      : { *(.debug_line) }
    .debug_line_str 0  : { *(.debug_line_str) }
    .debug_str 0       : { *(.debug_str) }
    .debug_loclists 0  : { *(.debug_loclists) }
    .debug_rnglists 0  : { *(.debug_rnglists) }

    /* Unwinding tables (none are generated), and the linker's own sections
       for indirect functions, which bare metal does not have. */
    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.note*) *(.iplt) *(.rel.iplt) *(.igot.plt) }
}
