/*
 * xparameters.h: in place of the xparameters.h a Vitis BSP generates for a
 * design; the boot loader needs only the PS's fixed base addresses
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
 * Xilinx's BSP headers (xil_types.h, xil_io.h, the drivers' *_hw.h) are used
 * unchanged from embeddedsw; they include two files a BSP generates,
 * bspconfig.h and this one. Here they are written by hand: the PS's
 * addresses come from embeddedsw's xparameters_ps.h for the Cortex-A9.
 */

#ifndef __ZYNQ_BOOT_BSP_XPARAMETERS_H__
#define __ZYNQ_BOOT_BSP_XPARAMETERS_H__

#include "xparameters_ps.h"

#endif /* __ZYNQ_BOOT_BSP_XPARAMETERS_H__ */
