#
# common.py: what bootgen's helpers share: its error, the alignment rules
# and little-endian word helpers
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
# Alignment (UG585 v1.8.1): the FSBL's Source Offset at or above 0x8C0 and
# 64-byte aligned (6.3.2); every DevC DMA transaction 64-byte aligned, so
# that none crosses a 4 KiB boundary (6.4.6). Everything the PCAP reads or
# writes therefore starts at a 64-byte boundary and is a whole number of 64
# bytes long. Pages (4 KiB) inside linux.img are the kernel's alignment.

import struct

ALIGN = 64                      # DevC DMA and section alignment
PAGE = 4096                     # alignment inside linux.img
MIB = 1 << 20
WINDOW = 16 * MIB               # the QSPI's linear window (DC-ARCH-BOOT-007)


class BootgenError(Exception):
    """A problem with an input or the layout, reported without a traceback."""


def u32(data, offset):
    """The little-endian word at offset."""
    return struct.unpack_from("<I", data, offset)[0]


def align_up(value, alignment=ALIGN):
    """value rounded up to a multiple of alignment (a power of two)."""
    assert alignment & (alignment - 1) == 0, "alignment must be a power of two"
    return (value + alignment - 1) & ~(alignment - 1)


def pad(data, alignment=ALIGN, fill=0xFF):
    """data padded with fill to a multiple of alignment."""
    return bytes(data) + bytes([fill]) * (align_up(len(data), alignment) - len(data))


def checksum(data):
    """Inverted sum of the little-endian words of data, as the boot header
    and the partition headers use it."""
    return ~sum(struct.unpack("<%dI" % (len(data) // 4), data)) & 0xFFFFFFFF


def size_value(value, what):
    """A size or address from the configuration: an int, or a string with
    an optional k or M suffix ("16M", "0x02000000")."""
    if isinstance(value, int) and not isinstance(value, bool):
        return value
    if isinstance(value, str):
        text, scale = value.strip(), 1
        if text[-1:] in ("k", "K"):
            text, scale = text[:-1], 1 << 10
        elif text[-1:] == "M":
            text, scale = text[:-1], MIB
        try:
            return int(text, 0) * scale
        except ValueError:
            pass
    raise BootgenError("%s: %r is not a number" % (what, value))
