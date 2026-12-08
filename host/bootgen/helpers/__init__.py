#
# __init__.py: bootgen's helpers, one module per part of the flash image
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
# common        shared constants, BootgenError, word and alignment helpers
# config        Config: the YAML configuration
# fsbl          Fsbl: zynq-boot's boot.bin, the FSBL
# partitions    ImageHeader, PartitionHeader: Xilinx's headers
# bitstream     Bitstream: a Vivado .bit, prepared for the PCAP
# fdt           Node, DeviceTree: the flattened device tree
# cramfs        Cramfs: the root filesystem, checked
# zimage        ZImage: the compressed kernel, checked
# linux_image   LinuxImage: DTB, cramfs and zImage at the kernel's load
#               address
# flash_image   FlashImage: the whole flash image, built and parsed back
