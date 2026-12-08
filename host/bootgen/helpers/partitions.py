#
# partitions.py: the Xilinx image and partition headers, unsigned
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
# The format Xilinx's bootgen writes for the Zynq-7000, without the
# authentication certificates (attribute bit 15 clear). Offsets and lengths
# in the tables count 32-bit words, addresses are bytes. zynq-boot reserves
# the tables in its own boot header (fsbl.py); these classes pack and read
# single headers, each 64 bytes.
#
#   image header table   version 0x01020000, partition count, offset of the
#                        first partition header, of the first image header,
#                        of the header certificate (0: none)
#   image header         per partition: offset of the next image header (0:
#                        last), of its partition header, the partition count
#                        and its name, each 4-byte group stored reversed
#   partition header     16 words: lengths, load and execution address, data
#                        offset, attributes (the destination in bits 6:4,
#                        the data's checksum type in 14:12, 1 for MD5), ...,
#                        the data's checksum's offset (word 0x20), ...,
#                        checksum (the last word, the inverted sum of the 15
#                        before it); a header of zeros but for its checksum
#                        ends the list

import struct

from .common import ALIGN, BootgenError, align_up, checksum, pad, u32

IHT_VERSION = 0x01020000
DEST_PS, DEST_PL = 1, 2                 # attribute bits 6:4: the destination
CHECKSUM_MD5 = 1                        # attribute bits 14:12: the data's checksum
CHECKSUM_SHIFT = 12
CHECKSUM_OFFSET = 0x20                  # the header's word of the checksum's offset
MD5_SIZE = 16
HEADER_SIZE = 0x40


class PartitionHeader:
    """One partition: its length in bytes, load and entry addresses, the
    destination, the data's flash offset (set when laid out). A partition
    the PCAP's DMA moves (dma) must be 64-byte aligned in length, load
    address and offset (DC-HW-ZYNQ-005); the FSBL, which the BootROM
    copies, need only be whole words."""

    def __init__(self, name, length, load, entry, dest, dma=True):
        """The partition name of length bytes, loaded at load and entered at
        entry, for dest (DEST_PS, DEST_PL); dma when the PCAP's DMA moves
        it. BootgenError when its length or load address is not aligned."""
        if length % 4 or (dma and (length % ALIGN or load % ALIGN)):
            raise BootgenError("%s: length 0x%x or load address 0x%x not %s-aligned"
                               % (name, length, load, "64-byte" if dma else "word"))
        self.name, self.length, self.load, self.entry, self.dest = name, length, load, entry, dest
        self.dma = dma
        self.offset = None              # data's flash offset
        self.image_header = None        # its image header's flash offset
        self.md5_offset = None          # its data's MD5's flash offset

    @property
    def words(self):
        """The partition's length in 32-bit words."""
        return self.length // 4

    def pack(self):
        """The header's 64 bytes, its checksum last; its offsets set first."""
        assert self.offset is not None and self.offset % ALIGN == 0
        assert self.image_header is not None and self.md5_offset is not None
        words = (self.words, self.words, self.words,        # encrypted, plain, total length
                 self.load, self.entry, self.offset // 4,
                 self.dest << 4 | CHECKSUM_MD5 << CHECKSUM_SHIFT,   # attributes: MD5, no AC
                 1, self.md5_offset // 4,                   # sections, checksum offset
                 self.image_header // 4, 0,                 # image header, no AC
                 0, 0, 0, 0)
        raw = struct.pack("<15I", *words)
        return raw + struct.pack("<I", checksum(raw))

    @classmethod
    def unpack(cls, raw, where):
        """(fields) of a partition header read back; None for the end."""
        if u32(raw, 0x3C) != checksum(raw[:0x3C]):
            raise BootgenError("partition header at 0x%x: bad checksum" % where)
        words = struct.unpack("<16I", raw)
        if not any(words[:15]):
            return None
        return {"length": words[0] * 4, "load": words[3], "entry": words[4],
                "offset": words[5] * 4, "dest": (words[6] >> 4) & 7,
                "checksum": (words[6] >> CHECKSUM_SHIFT) & 7, "md5_offset": words[8] * 4,
                "image_header": words[9] * 4, "certificate": words[10] * 4}


class ImageHeader:
    """The name of one partition, as an image header."""

    @staticmethod
    def pack(name, next_offset, partition_offset):
        """The image header of the partition name, the next image header at
        next_offset, its partition header at partition_offset, padded to
        64 bytes. BootgenError when the name does not fit."""
        raw = name.encode("ascii")
        if len(raw) > 43:
            raise BootgenError("partition name %r longer than an image header holds" % name)
        out = bytearray(16 + align_up(len(raw) + 1, 4) + 4)
        struct.pack_into("<III", out, 0, next_offset // 4, partition_offset // 4, 0)
        struct.pack_into("<I", out, 12, 1)                  # one partition
        for i, ch in enumerate(raw):
            out[16 + (i & ~3) + 3 - (i & 3)] = ch
        return pad(bytes(out), ALIGN, 0)

    @staticmethod
    def name(raw):
        """The partition's name read back from the image header raw."""
        chars = bytearray()
        for i in range(16, len(raw) - 3, 4):
            group = raw[i:i + 4][::-1]
            chars += group
            if 0 in group:
                break
        return chars.split(b"\0")[0].decode("ascii", "replace")
