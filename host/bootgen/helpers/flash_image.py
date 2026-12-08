#
# flash_image.py: the whole flash image, laid out, checked, written, and
# parsed back for bootgen's info command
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
# In flash order (DC-ARCH-BOOT-006, -007):
#
#   0x000    zynq-boot's boot.bin: boot header, its reserved partition
#            tables filled (fsbl.py), the FSBL image at its Source Offset
#   next 64  the bitstream (optional), for the PCAP
#   next 64  linux.img, for the PCAP in loopback to kernel.load
#   next 64  the MD5 of each partition's data, 16 bytes each, in the
#            tables' order: zynq-boot, the bitstream, linux.img; each
#            partition header names its own (Xilinx's checksum type MD5)
#   end      below 16 MiB (the linear window)
#
# Gaps are 0xFF, as erased flash. How the rest of the flash is used (its
# partitions for Linux) is the board's device tree's, not the image's.

import hashlib
import struct

from .bitstream import Bitstream
from .common import ALIGN, BootgenError, align_up, u32
from .cramfs import Cramfs
from .fdt import DeviceTree
from .fsbl import IHT_WORD, PHT_WORD, Fsbl
from .linux_image import LinuxImage
from .partitions import CHECKSUM_MD5, DEST_PL, DEST_PS, HEADER_SIZE, MD5_SIZE, ImageHeader, PartitionHeader
from .zimage import ZImage

DEST_NAMES = {DEST_PS: "PS", DEST_PL: "PL"}


class FlashImage:
    """The image for a Config: build() returns its bytes and sets layout
    (name, flash offset, length, load, entry, destination), end,
    linux (the LinuxImage) and warnings."""

    def __init__(self, config):
        """Reads the parts that config names. BootgenError when one cannot be
        read or is not what it must be."""
        self.config = config
        self.fsbl = Fsbl(config.fsbl)
        self.bitstream = Bitstream(config.bitstream) if config.bitstream else None
        self.zimage = self.cramfs = self.linux = None
        if config.kernel_load is not None:
            self.zimage = ZImage(config.zimage)
            self.cramfs = Cramfs(config.rootfs) if config.rootfs else None
            try:
                dtb = open(config.dtb, "rb").read()
            except OSError as e:
                raise BootgenError("%s: %s" % (config.dtb, e))
            self.linux = LinuxImage(config.kernel_load, dtb, self.zimage, self.cramfs,
                                    config.cmdline, config.dtb)

    def build(self):
        """The image's bytes; sets layout, end, table and warnings. BootgenError
        when it ends beyond the linear window, or from a part."""
        linux = self.linux.build() if self.linux else None
        parts, blobs = [], []
        if self.bitstream:
            parts.append(PartitionHeader("fpga.bit", len(self.bitstream.data), 0, 0, DEST_PL))
            blobs.append(self.bitstream.data)
        if linux is not None:
            parts.append(PartitionHeader("linux.img", len(linux), self.linux.load,
                                         self.linux.entry, DEST_PS))
            blobs.append(linux)
        at = align_up(len(self.fsbl.data))
        for part, blob in zip(parts, blobs):
            part.offset, at = at, align_up(at + len(blob))
        # The MD5s behind the last container, zynq-boot's first.
        md5_at = at
        for i, part in enumerate(parts, 1):
            part.md5_offset = md5_at + i * MD5_SIZE
        end = md5_at + (len(parts) + 1) * MD5_SIZE
        if end > self.config.window:
            raise BootgenError("the image ends at 0x%x, beyond the 0x%x-byte linear window "
                               "(DC-ARCH-BOOT-007)" % (end, self.config.window))

        out = bytearray(b"\xFF" * end)
        out[0:len(self.fsbl.data)] = self.fsbl.patched(parts, md5_at)
        for part, blob in zip(parts, blobs):
            out[part.offset:part.offset + len(blob)] = blob
        loader = out[self.fsbl.source_offset:self.fsbl.source_offset + self.fsbl.length]
        for i, data in enumerate([loader] + blobs):
            out[md5_at + i * MD5_SIZE:md5_at + (i + 1) * MD5_SIZE] = hashlib.md5(data).digest()
        self.end = end
        self.warnings = list(self.linux.warnings) if self.linux else []
        self.layout = [("zynq-boot", self.fsbl.source_offset, self.fsbl.length, self.fsbl.entry,
                        self.fsbl.entry, "PS")]
        self.layout += [(p.name, p.offset, p.length, p.load, p.entry, DEST_NAMES[p.dest])
                        for p in parts]
        self.table = (self.fsbl.iht, self.fsbl.source_offset - self.fsbl.iht)
        return bytes(out)

    # --- reading an image back ---------------------------------------

    @staticmethod
    def parse(data):
        """An image's tables and the DTB in its linux.img, checked: a dict
        with "partitions" (name, offset, length, load, entry, destination),
        "md5" (name: "ok", or "none" for a partition without one: the
        loader's own build), "end", and, from the DTB, "bootargs" and
        "regions". A partition whose data does not match its MD5 is
        refused."""
        if len(data) < 0x8C0 or u32(data, 0x20) != 0xAA995566:
            raise BootgenError("not a Zynq boot image")
        iht, pht = u32(data, IHT_WORD), u32(data, PHT_WORD)
        if not iht or not pht:
            raise BootgenError("no partition table: the loader alone, not a full image")
        version, count, first_ph, first_ih, _ = struct.unpack_from("<5I", data, iht)
        if version != 0x01020000 or first_ph * 4 != pht:
            raise BootgenError("bad image header table at 0x%x" % iht)
        parts, md5s, at, end = [], {}, pht, 0
        for _ in range(count):              # As zynq-boot reads them: count headers.
            fields = PartitionHeader.unpack(data[at:at + HEADER_SIZE], at)
            at += HEADER_SIZE
            if fields is None:
                raise BootgenError("%d partitions listed, a null header at 0x%x" % (count, at - 64))
            ih = fields["image_header"]
            name = ImageHeader.name(data[ih:ih + 0x40])
            if fields["offset"] % ALIGN:
                raise BootgenError("%s: data at 0x%x, not 64-byte aligned" % (name, fields["offset"]))
            if fields["offset"] + fields["length"] > len(data):
                raise BootgenError("%s: data beyond the image" % name)
            # Its data against its MD5: Xilinx's checksum type 1.
            md5s[name] = "none"
            if fields["checksum"] == CHECKSUM_MD5:
                md5 = data[fields["md5_offset"]:fields["md5_offset"] + MD5_SIZE]
                if (len(md5) != MD5_SIZE or hashlib.md5(data[fields["offset"]:fields["offset"]
                                                             + fields["length"]]).digest() != md5):
                    raise BootgenError("%s: its data does not match its MD5" % name)
                md5s[name] = "ok"
                end = max(end, fields["md5_offset"] + MD5_SIZE)
            parts.append((name, fields["offset"], fields["length"], fields["load"],
                          fields["entry"], DEST_NAMES.get(fields["dest"], "?")))
            end = max(end, fields["offset"] + fields["length"])
        info = {"partitions": parts, "md5": md5s, "end": end}
        linux = next((p for p in parts if p[0] == "linux.img"), None)
        if linux:
            tree = DeviceTree(data[linux[1]:linux[1] + linux[2]], "linux.img's DTB")
            info.update(bootargs=tree.bootargs(), regions=tree.regions())
        return info
