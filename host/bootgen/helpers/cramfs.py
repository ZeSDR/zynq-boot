#
# cramfs.py: the cramfs root filesystem, checked for being mountable in
# place from memory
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
# The kernel mounts it from a phram MTD region (root=mtd:rootfs): nothing
# is copied or unpacked at boot, pages are inflated when first read. It
# must be in the CPU's byte order (little-endian; mkfs.cramfs -N little),
# have its superblock at 0 or 0x200 (mkfs.cramfs -p), and every block
# compressed: only extended block pointers (mkcramfs -x or -X) allow
# uncompressed blocks, so they are refused. cramfs compresses with zlib
# only.

import struct
import zlib

from .common import PAGE, BootgenError, pad, u32

MAGIC = struct.pack("<I", 0x28CD3D45)
SIGNATURE = b"Compressed ROMFS"
FLAG_FSID_V2 = 0x1                      # CRC over the image
FLAG_EXT_BLOCK_POINTERS = 0x800


class Cramfs:
    """data: the image padded to whole pages with zeros; size: as read."""

    def __init__(self, path):
        """Reads the cramfs image at path. BootgenError when it cannot be read,
        is no little-endian cramfs, is truncated, has extended block
        pointers or fails its CRC."""
        self.path = path
        try:
            raw = open(path, "rb").read()
        except OSError as e:
            raise BootgenError("%s: %s" % (path, e))
        sb = next((o for o in (0, 0x200) if raw[o:o + 4] in (MAGIC, MAGIC[::-1])), None)
        if sb is None or raw[sb + 16:sb + 32] != SIGNATURE:
            self._fail("not a cramfs image")
        if raw[sb:sb + 4] != MAGIC:
            self._fail("big-endian; build it with mkfs.cramfs -N little")
        size, flags = struct.unpack_from("<II", raw, sb + 4)
        if size > len(raw):
            self._fail("truncated")
        if flags & FLAG_EXT_BLOCK_POINTERS:
            self._fail("extended block pointers (mkcramfs -x or -X) allow uncompressed "
                       "blocks; build it without them")
        if flags & FLAG_FSID_V2:
            image = bytearray(raw[sb:size])
            image[32:36] = bytes(4)
            if zlib.crc32(image) != u32(raw, sb + 32):
                self._fail("CRC mismatch")
        self.size = len(raw)
        self.data = pad(raw, PAGE, 0)

    def _fail(self, why):
        """Raises BootgenError for the image with the reason why."""
        raise BootgenError("%s: %s" % (self.path, why))
