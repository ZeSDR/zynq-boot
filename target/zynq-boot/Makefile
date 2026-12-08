#
# Makefile: builds the bare-metal boot loader: the C tables from the
# design's ps7_init.tcl, the ELF and the flash image
#
# Copyright (c) 2026 Milosch Meriac <meriac@bitqan.ae>
#    developed at Bitqan Systems Design (bitqan.ae)
#         From Idea to Manufacturable Product
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
#
# SPDX-License-Identifier: Apache-2.0
#


# Run here, or by the top-level Makefile (make boot, with the build's
# ps7_init.tcl). All output goes to BUILD, outside the source tree; the
# generated ps7_init_data.h too, so git never sees it.
#
#   PS7_INIT  Vivado's ps7_init.tcl, written with the design's PS IP
#             (required for the build)
#   BOARD     the board description, boards/<BOARD>/board.h (required
#             for every target but clean: there is no default board)
#   DIAG      1: the diagnostics build (speed tests, memory test), into
#             the repository's build/boot-diag unless BUILD says
#             otherwise
#   BUILD     output directory (default the repository's build/boot)
#   CROSS     toolchain prefix (default arm-none-eabi-, the builder
#             image's: make boot in the repository's root runs in it)
#   BOOT_REVISION  the loader's version, its first line on the console
#             (default git describe --tags --abbrev=4 --dirty of this
#             repository; hello_world without git or tags)
#   FAULT_TEST  a test build that faults once the console is up: unaligned
#             (an unaligned word read), unmapped (a read where nothing
#             answers) or watchdog (a hang with the system watchdog armed
#             for 2 s, once); or, booted from a card, sdtimeout (the first
#             long read at the card's fast clock cut short, once); or,
#             booted from the flash, qspibad (the bitstream's first transfer
#             begun past its sync word, once); use its own BUILD, the image
#             is not for normal use

PS7_INIT ?=
DIAG     ?=
BUILD    ?= ../../build/boot$(if $(filter 1,$(DIAG)),-diag)
CROSS    ?= arm-none-eabi-

BOOT_REVISION ?= $(shell git describe --tags --abbrev=4 --dirty 2>/dev/null)
ifeq ("$(BOOT_REVISION)","")
    BOOT_REVISION := hello_world
endif

# The boards, a description each; one of them, and no other name, is taken
# by every target but clean.
BOARDS := $(sort $(patsubst boards/%/board.h,%,$(wildcard boards/*/board.h)))
ifneq ($(filter-out clean,$(or $(MAKECMDGOALS),all)),)
ifeq ($(and $(filter 1,$(words $(BOARD))),$(filter $(BOARDS),$(BOARD))),)
$(error name the board: BOARD=<board>, one of: $(BOARDS))
endif
endif

CC      := $(CROSS)gcc
OBJCOPY := $(CROSS)objcopy
SIZE    := $(CROSS)size

ESW := src/3rdparty/embeddedsw
BSP := $(ESW)/lib/bsp/standalone/src
TFP := src/3rdparty/tinyprintf

# Xilinx's headers, unchanged, as system headers (their warnings are not
# ours); include/bsp has the two files a Vitis BSP would generate.
INCLUDES := -Isrc -Iboards/$(BOARD) -Iinclude/bsp -I$(BUILD) \
            -isystem $(BSP)/common \
            -isystem $(BSP)/arm/cortexa9 \
            -isystem $(BSP)/arm/common/gcc \
            -isystem $(ESW)/XilinxProcessorIPLib/drivers/uartps/src \
            -isystem $(ESW)/XilinxProcessorIPLib/drivers/devcfg/src \
            -isystem $(ESW)/XilinxProcessorIPLib/drivers/qspips/src \
            -isystem $(ESW)/XilinxProcessorIPLib/drivers/wdtps/src \
            -isystem $(ESW)/XilinxProcessorIPLib/drivers/gpiops/src \
            -isystem $(ESW)/XilinxProcessorIPLib/drivers/sdps/src \
            -isystem $(TFP)

# Bare metal: no C library, no start files; every function and variable a
# section of its own, so the linker drops what nothing uses. Unaligned
# accesses fault with the MMU off. Loops stay loops, never memcpy or memset
# calls. The C library's headers (newlib's) are only included, by Xilinx's
# BSP headers; nothing of newlib is linked.
CFLAGS := -mcpu=cortex-a9 -marm -mfloat-abi=soft -mno-unaligned-access \
          -std=gnu11 -Os -ffreestanding -fno-builtin -nostdlib \
          -fno-tree-loop-distribute-patterns \
          -ffunction-sections -fdata-sections -fno-common \
          -fno-unwind-tables -fno-asynchronous-unwind-tables \
          -fno-stack-protector -fno-pic \
          -DPRINTF_LONG_SUPPORT -MMD -MP
WARN   := -Wall -Wextra -Werror

ifeq ($(DIAG),1)
CFLAGS += -DBOOT_DIAG
endif

# SD_DEBUG=1: the SD driver traces every command and the controller's state
# on the console, for a card's bring-up.
ifeq ($(SD_DEBUG),1)
CFLAGS += -DBOOT_SD_DEBUG
endif

# FAULT_TEST from make's command line alone, never from the environment.
FAULT_TEST :=
ifneq ($(FAULT_TEST),)
ifeq ($(filter unaligned unmapped watchdog sdtimeout qspibad,$(FAULT_TEST)),)
$(error FAULT_TEST must be unaligned, unmapped, watchdog, sdtimeout or qspibad)
endif
CFLAGS += -DBOOT_FAULT_TEST_$(shell echo $(FAULT_TEST) | tr a-z A-Z)
endif

# libgcc, the compiler's own support library, is the one library linked:
# tinyprintf divides, and the Cortex-A9 has no divide instruction
# (__aeabi_uidiv, __aeabi_uidivmod).
LDFLAGS := -nostdlib -nostartfiles -nodefaultlibs -Wl,-T,boot.ld \
           -Wl,--gc-sections -Wl,--orphan-handling=error \
           -Wl,--no-warn-rwx-segments -Wl,-Map,$(BUILD)/boot.map
LDLIBS  := -lgcc

# By area (cpu, drivers, boot, tools, common), in the order they are
# linked.
SOURCES := boot/boot_header.c cpu/vectors.c cpu/faults.c cpu/start.c common/common.c boot/main.c \
           drivers/ps7.c drivers/uart.c tools/memtest.c tools/memspeed.c cpu/mmu.c drivers/qspi.c \
           boot/image.c drivers/pcap.c drivers/watchdog.c cpu/handoff.c drivers/led.c drivers/resets.c \
           drivers/sd.c boot/fat.c tools/sdspeed.c
OBJECTS := $(SOURCES:%.c=$(BUILD)/%.o) $(BUILD)/tinyprintf.o

.PHONY: all clean FORCE

all: $(BUILD)/boot.bin

$(BUILD):
	mkdir -p $@

# What the build directory was built for: the board, DIAG, FAULT_TEST and the
# design's ps7_init.tcl (its path and its content). Rewritten only when one of
# them changes, which then rebuilds every object, so that a directory built
# for another board or design is never taken for this one.
BUILD_CONFIG = BOARD=$(BOARD) DIAG=$(DIAG) FAULT_TEST=$(FAULT_TEST) PS7_INIT=$(abspath $(PS7_INIT)) \
               $(if $(wildcard $(PS7_INIT)),$(firstword $(shell sha256sum $(PS7_INIT))))

$(BUILD)/config: FORCE | $(BUILD)
	@printf '%s\n' '$(BUILD_CONFIG)' > $@.tmp
	@if cmp -s $@.tmp $@; then rm $@.tmp; else mv $@.tmp $@; fi

$(BUILD)/ps7_init_data.h: tcl/ps7_init_to_c.tcl $(PS7_INIT) $(BUILD)/config | $(BUILD)
	@test -n "$(PS7_INIT)" || { echo "PS7_INIT is not set: make PS7_INIT=<the design's ps7_init.tcl>" >&2; exit 1; }
	tcl/ps7_init_to_c.tcl $(PS7_INIT) $@

$(BUILD)/drivers/ps7.o: $(BUILD)/ps7_init_data.h

# The revision as a header, rewritten only when it changes: a new commit
# or a dirty tree rebuilds main.o alone.
$(BUILD)/revision.h: FORCE | $(BUILD)
	@printf '#define BOOT_REVISION "%s"\n' '$(BOOT_REVISION)' > $@.tmp
	@if cmp -s $@.tmp $@; then rm $@.tmp; else mv $@.tmp $@; fi

$(BUILD)/boot/main.o: $(BUILD)/revision.h

# The loops over DDR are compiled for speed: at -Os each word costs about
# six cycles of loop overhead, which limits the CPU's DDR throughput, not
# the memory. -Ofast, and the Cortex-A9's NEON unit for vectorised loads
# and stores (softfp keeps the soft-float calling convention; reset_entry
# turns NEON on). Everything else stays small.
FAST := -Ofast -mfpu=neon -mfloat-abi=softfp
$(BUILD)/tools/memtest.o $(BUILD)/tools/memspeed.o: OPT = $(FAST)

$(BUILD)/%.o: src/%.c Makefile boards/$(BOARD)/board.h $(BUILD)/config | $(BUILD)
	@test -f $(BSP)/common/xil_types.h || { echo "embeddedsw is empty: git submodule update --init --recursive" >&2; exit 1; }
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(OPT) $(WARN) $(INCLUDES) -c $< -o $@

# Third-party code as it comes: compiled without our warnings.
$(BUILD)/tinyprintf.o: $(TFP)/printf.c | $(BUILD)
	$(CC) $(CFLAGS) -I$(TFP) -c $< -o $@

$(BUILD)/boot.elf: $(OBJECTS) boot.ld
	$(CC) $(CFLAGS) $(LDFLAGS) $(OBJECTS) $(LDLIBS) -o $@
	$(SIZE) $@

# The flash image: the boot header and the image, at their load addresses.
$(BUILD)/boot.bin: $(BUILD)/boot.elf
	$(OBJCOPY) -O binary $< $@

clean:
	rm -rf $(BUILD)

-include $(OBJECTS:.o=.d)
