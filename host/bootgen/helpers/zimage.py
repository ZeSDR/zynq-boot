#
# zimage.py: the ARM zImage, checked, its unpacked size and its compression
# read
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
# Its header (arch/arm/boot/compressed/head.S): the magic 0x016F2818 at
# 0x24, the image's start and end at 0x28 and 0x2C, and at 0x34 the magic
# 0x45454545 with, at 0x38, the offset of a table ("KLSZ") of the unpacked
# kernel's sizes: where the inflated size is stored, the bss size and
# TEXT_OFFSET. The decompressor unpacks the kernel to RAM start +
# TEXT_OFFSET (0x8000); RAM start is its own address rounded down to
# 128 MiB (AUTO_ZRELADDR). It copies itself away first only when it would
# overlap that kernel (DC-HW-ZYNQ-007). The payload's compression is read
# from its magic; the chain wants LZ4 (DC-ARCH-BOOT-010).

import struct

from .common import BootgenError, u32

MAGIC = 0x016F2818
SIZE_TABLE_MAGIC = 0x45454545
KLSZ = 0x5A534C4B
RAM_WINDOW = 128 << 20

# Payload magics, in the order searched (LZ4: the kernel's legacy frame).
COMPRESSION = (("lz4", b"\x02\x21\x4c\x18"), ("xz", b"\xfd7zXZ\x00"), ("lzo", b"\x89LZO"),
               ("gzip", b"\x1f\x8b\x08"), ("zstd", b"\x28\xb5\x2f\xfd"))


class ZImage:
    """data; kernel_end, the unpacked kernel's end from RAM start (or None
    without a size table); compression, the payload's ("unknown" if none
    is found)."""

    def __init__(self, path):
        """Reads the ARM zImage at path. BootgenError when it cannot be read or
        has no zImage magic."""
        self.path = path
        try:
            self.data = open(path, "rb").read()
        except OSError as e:
            raise BootgenError("%s: %s" % (path, e))
        d = self.data
        if len(d) < 0x40 or u32(d, 0x24) != MAGIC:
            raise BootgenError("%s: not an ARM zImage (no magic at 0x24)" % path)
        self.kernel_end = None
        if u32(d, 0x34) == SIZE_TABLE_MAGIC:
            table = u32(d, 0x38)
            if table + 20 <= len(d) and struct.unpack_from("<2I", d, table) == (6, KLSZ):
                size_off, bss, text_offset = struct.unpack_from("<3I", d, table + 8)
                if size_off + 4 <= len(d):
                    self.kernel_end = text_offset + u32(d, size_off) + bss
        self.compression = next((name for name, magic in COMPRESSION if magic in d), "unknown")
