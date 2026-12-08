#
# fsbl.py: zynq-boot's boot.bin, the FSBL, read and checked, and its
# reserved partition tables filled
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
# zynq-boot's build writes boot.bin as the BootROM reads it (UG585 v1.8.1,
# 6.3.2, Table 6-5; zynq-boot's src/boot/boot_header.c and src/boot/image.h):
# the boot header, the empty register table, Xilinx's partition tables reserved
# for the chain's partitions, then the image at the Source Offset. The tables'
# static parts are filled by the build: words 0x098 (the image header table's
# offset) and 0x09C (the partition headers'), the table listing zynq-boot
# alone, zynq-boot's image and partition header, the other image headers'
# links, the closing null header. bootgen fills the rest in place: the count,
# the other partitions' headers and names, the next links, the null header
# after the last (DC-ARCH-BOOT-006). Every byte outside the tables stays as it
# is; nothing is padded.

import struct

from .common import ALIGN, BootgenError, checksum, u32
from .partitions import (CHECKSUM_MD5, CHECKSUM_OFFSET, CHECKSUM_SHIFT, HEADER_SIZE, IHT_VERSION,
                         ImageHeader, PartitionHeader)

TABLE_HEADER_END = 0x8C0                # the BootROM's part ends here
WIDTH_DETECTION = 0xAA995566
IMAGE_ID = 0x584C4E58                  # "XLNX"
OCM_SIZE = 192 * 1024                  # the most the BootROM copies
IHT_WORD, PHT_WORD = 0x098, 0x09C      # the table offsets
REGISTERS = 0x0A0                      # the register initialisation table


class Fsbl:
    """The FSBL (zynq-boot's boot.bin): data is the file, image the part
    the BootROM copies to OCM at 0; iht and pht the tables' offsets, slots
    the partitions they have room for."""

    def __init__(self, path):
        """Reads zynq-boot's boot.bin at path and checks its boot header.
        BootgenError when it cannot be read or is not one."""
        self.path = path
        try:
            self.data = open(path, "rb").read()
        except OSError as e:
            raise BootgenError("%s: %s" % (path, e))
        self._check()
        self.image = self.data[self.source_offset:self.source_offset + self.length]

    def _fail(self, why):
        """Raises BootgenError for the file, not a zynq-boot boot.bin, with the
        reason why."""
        raise BootgenError("%s: not a zynq-boot boot.bin: %s" % (self.path, why))

    def _check(self):
        """Checks the boot header and sets the loader's offset, length and
        tables' places; fails on the first fault."""
        d = self.data
        if len(d) < TABLE_HEADER_END:
            self._fail("shorter than its boot header")
        if u32(d, 0x020) != WIDTH_DETECTION or u32(d, 0x024) != IMAGE_ID:
            self._fail("no width detection word and XLNX")
        if u32(d, 0x028) != 0:
            self._fail("encrypted")
        self.source_offset, self.length = u32(d, 0x030), u32(d, 0x034)
        self.entry = u32(d, 0x03C)
        if self.source_offset < TABLE_HEADER_END or self.source_offset % ALIGN:
            self._fail("Source Offset 0x%x below 0x8C0 or not 64-byte aligned" % self.source_offset)
        if self.entry % ALIGN or self.entry >= OCM_SIZE:
            self._fail("start of execution 0x%x" % self.entry)
        if u32(d, 0x040) != self.length:
            self._fail("total length differs from the image's (signed or encrypted?)")
        if not 0 < self.length <= OCM_SIZE or self.length % 4:
            self._fail("image length 0x%x" % self.length)
        if u32(d, 0x048) != checksum(d[0x020:0x048]):
            self._fail("header checksum")
        if len(d) != self.source_offset + self.length:
            self._fail("0x%x bytes, not header and image (0x%x)" % (len(d), self.source_offset + self.length))
        if u32(d, REGISTERS) != 0xFFFFFFFF:
            self._fail("its register table is not empty")

        # The reserved tables, as the build filled them.
        self.iht, self.pht = u32(d, IHT_WORD), u32(d, PHT_WORD)
        version, count, first_ph, first_ih, cert = struct.unpack_from("<5I", d, self.iht)
        if (self.iht < TABLE_HEADER_END or version != IHT_VERSION or first_ph * 4 != self.pht
                or cert or not self.iht < first_ih * 4 < self.pht < self.source_offset):
            self._fail("no partition tables reserved in its header (an older zynq-boot?)")
        self.images = first_ih * 4
        self.slots = (self.pht - self.images) // HEADER_SIZE
        if (self.source_offset - self.pht) // HEADER_SIZE != self.slots + 1:
            self._fail("its tables have room for %d image headers but not as many partitions"
                       % self.slots)
        if count != 1:
            self._fail("its table lists %d partitions: already a full image?" % count)
        own = PartitionHeader.unpack(d[self.pht:self.pht + HEADER_SIZE], self.pht)
        if own is None or (own["offset"], own["length"]) != (self.source_offset, self.length):
            self._fail("its own partition header does not describe its image")

    def patched(self, partitions, md5_offset):
        """The file with the tables listing zynq-boot and partitions
        (PartitionHeader, offsets set), zynq-boot's own header naming its
        data's MD5 at md5_offset; every byte outside the tables as it
        was."""
        if len(partitions) + 1 > self.slots:
            raise BootgenError("%s: room for %d partitions besides zynq-boot, not %d"
                               % (self.path, self.slots - 1, len(partitions)))
        out = bytearray(self.data)
        count = len(partitions) + 1
        # zynq-boot's own header: its data's MD5, the header's sum anew.
        attributes = (u32(out, self.pht + 0x18) & ~(7 << CHECKSUM_SHIFT)
                      | CHECKSUM_MD5 << CHECKSUM_SHIFT)
        struct.pack_into("<I", out, self.pht + 0x18, attributes)
        struct.pack_into("<I", out, self.pht + CHECKSUM_OFFSET, md5_offset // 4)
        struct.pack_into("<I", out, self.pht + 0x3C, checksum(out[self.pht:self.pht + 0x3C]))
        struct.pack_into("<I", out, self.iht + 4, count)
        for i, part in enumerate(partitions, 1):
            ih = self.images + i * HEADER_SIZE
            ph = self.pht + i * HEADER_SIZE
            part.image_header = ih
            out[ih:ih + HEADER_SIZE] = ImageHeader.pack(part.name, 0, ph)
            out[ph:ph + HEADER_SIZE] = part.pack()
        for i in range(count - 1):                      # the image headers' links
            struct.pack_into("<I", out, self.images + i * HEADER_SIZE,
                             (self.images + (i + 1) * HEADER_SIZE) // 4)
        null = self.pht + count * HEADER_SIZE
        out[null:null + HEADER_SIZE] = bytes(60) + struct.pack("<I", checksum(bytes(60)))
        assert u32(out, 0x048) == checksum(out[0x020:0x048])   # Still valid.
        return bytes(out)
