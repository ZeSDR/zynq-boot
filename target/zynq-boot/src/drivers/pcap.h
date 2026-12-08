/*
 * pcap.h: exports of pcap.c: transfers by the DevC DMA, to the PL through
 * the PCAP and to memory in loopback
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

#ifndef __ZYNQ_BOOT_DRIVERS_PCAP_H__
#define __ZYNQ_BOOT_DRIVERS_PCAP_H__

#include <stdint.h>

#include "common/post.h"

/* Why a transfer failed: the PCAP's POST codes (post.h). Which container
   it was, the step in the marker tells (start.h). */
enum pcap_error {
    PCAP_OK          = 0,
    PCAP_NO_PL_POWER = POST_CODE(POST_PCAP, 0x01),  /* MCTRL[PCFG_POR_B]: still off after 1 s. */
    PCAP_NO_INIT     = POST_CODE(POST_PCAP, 0x02),  /* INIT did not follow PROG_B. */
    PCAP_TIMEOUT     = POST_CODE(POST_PCAP, 0x03),  /* No DMA done in time. */
    PCAP_NO_DONE     = POST_CODE(POST_PCAP, 0x04),  /* The PL did not report DONE. */
    PCAP_DMA_ERROR   = POST_CODE(POST_PCAP, 0x05),  /* INT_STS error bits, in detail. */
};

/* Starts the PL's configuration with the bitstream at the address source
   (words for the PCAP, 64-byte aligned, length a multiple of 64 bytes):
   the end of the PL's power-on reset awaited (after a power-on the loader
   is there first), level shifters PS to PL, PROG_B pulsed, the DMA to the
   PCAP started. */
uint32_t pcap_bitstream_start(uintptr_t source, uint32_t length);

/* After pcap_bitstream_start: DMA done and PL DONE awaited. */
uint32_t pcap_bitstream_done(void);

/* The PL configured with the bitstream at flash_offset in the QSPI's
   window: pcap_bitstream_start, then pcap_bitstream_done. */
uint32_t pcap_load_bitstream(uint32_t flash_offset, uint32_t length);

/* How long the last pcap_bitstream_start waited for the PL's power-on
   reset to end, in timer ticks (common.h); 0 when the PL was ready. */
extern uint32_t pcap_power_wait;

/* Copies length bytes (a multiple of 64) from flash_offset to dest in
   memory (64-byte aligned, not in the lowest 512 KB of DDR) by the DMA
   in loopback, past the PCAP. */
uint32_t pcap_copy(uint32_t flash_offset, uint32_t dest, uint32_t length);

#endif /* __ZYNQ_BOOT_DRIVERS_PCAP_H__ */
