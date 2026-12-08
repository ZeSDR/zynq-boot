#
# bitstream.py: a Vivado .bit file, prepared for the PCAP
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
# The .bit header: a length-prefixed magic, a 2-byte value, then the fields
# 'a' design, 'b' part, 'c' date, 'd' time (each a 2-byte length and text),
# and 'e' with the 4-byte length of the configuration data. The data is
# big-endian 32-bit words; the PCAP takes them little-endian. bootgen drops
# the header, swaps the words and pads with NOP words to whole 64 bytes for
# the DMA (DC-HW-ZYNQ-005). A compressed bitstream (Vivado's
# BITSTREAM.GENERAL.COMPRESS) is taken as it is.

import struct

from .common import ALIGN, BootgenError

SYNC_WORD = 0xAA995566
NOP = 0x20000000
ZYNQ_PARTS = ("xc7z", "7z", "xa7z", "a7z", "xq7z", "q7z")


class Bitstream:
    """design, part, date, time from the header; data, the words for the
    PCAP; size, the configuration data's length before padding."""

    def __init__(self, path):
        """Reads the .bit file at path. BootgenError when it cannot be read,
        has no valid header, is no Zynq-7000's or has no sync word."""
        self.path = path
        try:
            raw = open(path, "rb").read()
        except OSError as e:
            raise BootgenError("%s: %s" % (path, e))
        self._pos, self._raw = 0, raw
        if self._field() != b"\x0f\xf0" * 4:
            self._fail("not a .bit file")
        self._take(2)
        text = {}
        for tag in "abcd":
            if self._take(1) != tag.encode():
                self._fail("bad header")
            text[tag] = self._field().decode("ascii", "replace")
        if self._take(1) != b"e":
            self._fail("bad header")
        length = struct.unpack(">I", self._take(4))[0]
        body = raw[self._pos:self._pos + length]
        if len(body) != length or length % 4:
            self._fail("bad configuration data length")
        self.design, self.part, self.date, self.time = (text[t] for t in "abcd")
        if not self.part.startswith(ZYNQ_PARTS):
            self._fail("part %s is not a Zynq-7000" % self.part)
        words = struct.unpack(">%dI" % (length // 4), body)
        if SYNC_WORD not in words[:64]:
            self._fail("no sync word")
        self.size = length
        data = struct.pack("<%dI" % len(words), *words)
        self.data = data + struct.pack("<I", NOP) * ((-len(data) % ALIGN) // 4)

    def _fail(self, why):
        """Raises BootgenError for the file with the reason why."""
        raise BootgenError("%s: %s" % (self.path, why))

    def _take(self, n):
        """The header's next n bytes; fails when the header ends before."""
        if self._pos + n > len(self._raw):
            self._fail("truncated header")
        self._pos += n
        return self._raw[self._pos - n:self._pos]

    def _field(self):
        """The header's next field, a 2-byte big-endian length and its bytes,
        without its trailing NULs."""
        return self._take(struct.unpack(">H", self._take(2))[0]).rstrip(b"\0")
