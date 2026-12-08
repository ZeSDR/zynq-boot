#
# linux_image.py: linux.img, the DTB, the cramfs root and the zImage at the
# kernel's load address, with the DTB edited to describe them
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
# Layout at kernel.load (DC-ARCH-BOOT-009):
#
#   +0     DTB, page padded; the partition's load address, so r2
#   +r     cramfs root, page aligned (optional), mounted in place with
#          root=mtd:rootfs from the phram region "rootfs"
#   +z     zImage, page aligned, the partition's entry; last, because its
#          decompressor uses the memory right after it (bss, stack, heap)
#
# The DTB's region nodes hold numbers that depend on the DTB's own size, so
# the layout is repeated until it is stable.
# Placement rules: the kernel unpacks below kernel.load; the zImage ends in
# the first 128 MiB; kernel.load is above the lowest 512 KB of DDR, which
# the PCAP's DMA cannot write (DC-HW-ZYNQ-006).

from .common import ALIGN, PAGE, BootgenError, align_up, pad
from .fdt import DeviceTree
from .zimage import RAM_WINDOW

DMA_FLOOR = 512 * 1024
ROOT_ARGS = ["root=mtd:rootfs", "rootfstype=cramfs", "ro"]


def root_cmdline(bootargs):
    """bootargs pointing the kernel at the in-place cramfs: root=,
    rootfstype=, ro and rw replaced, every other argument kept in order;
    arguments after "--" belong to init."""
    words = bootargs.split()
    split = words.index("--") if "--" in words else len(words)
    kernel = [w for w in words[:split] if w.split("=")[0] not in ("root", "rootfstype", "ro", "rw")]
    return " ".join(kernel + ROOT_ARGS + words[split:])


class LinuxImage:
    """linux.img for load, from a DTB blob, a ZImage and a Cramfs (or
    None). build() returns the data (64-byte padded); entry, bootargs,
    regions and the warnings are set by it."""

    def __init__(self, load, dtb_blob, zimage, cramfs=None, cmdline=None, dtb_name="DTB"):
        """linux.img at the DDR address load, from the DTB dtb_blob (named
        dtb_name in a message), the ZImage zimage, the Cramfs cramfs (or
        None) and the command line cmdline (None: the DTB's own).
        BootgenError when load is below the DMA's floor or not page-aligned."""
        self.load, self.zimage, self.cramfs = load, zimage, cramfs
        self.dtb_blob, self.cmdline, self.dtb_name = dtb_blob, cmdline, dtb_name
        self.warnings = []
        if load < DMA_FLOOR:
            raise BootgenError("kernel.load 0x%x is in the lowest 512 KB of DDR, which the "
                               "PCAP's DMA cannot write" % load)
        if load % PAGE:
            raise BootgenError("kernel.load 0x%x is not 4 KiB aligned" % load)

    def build(self):
        """linux.img's bytes, padded to 64 bytes; sets entry, bootargs, layout,
        regions and warnings. BootgenError when the zImage would end beyond
        the first 128 MiB of RAM or the kernel unpacks over linux.img."""
        tree = DeviceTree(self.dtb_blob, self.dtb_name)
        bootargs = self.cmdline if self.cmdline is not None else (tree.bootargs() or "")
        if self.cramfs is not None:
            bootargs = root_cmdline(bootargs)
        if "earlyprintk" in bootargs.split():
            self.warnings.append("the command line holds earlyprintk: a debug image, "
                                 "not for production (DC-ARCH-BOOT-012)")
        tree.set_bootargs(bootargs)

        rootfs = self.cramfs.data if self.cramfs is not None else b""
        rootfs_off = PAGE
        while True:
            zimage_off = rootfs_off + len(rootfs)
            regions = [("dtb", self.load, rootfs_off, True),
                       ("zimage", self.load + zimage_off, align_up(len(self.zimage.data), PAGE),
                        False)]
            if rootfs:
                regions.insert(1, ("rootfs", self.load + rootfs_off, len(rootfs), True))
            tree.set_regions(regions)
            dtb = tree.build()
            if len(dtb) <= rootfs_off:
                break
            rootfs_off = align_up(len(dtb), PAGE)

        self.entry = self.load + zimage_off
        zimage_end = self.entry + len(self.zimage.data)
        if zimage_end > RAM_WINDOW:
            raise BootgenError("the zImage would end at 0x%x; it must lie in the first 128 MiB "
                               "of RAM (lower kernel.load)" % zimage_end)
        if self.zimage.kernel_end is None:
            self.warnings.append("the zImage has no size table: check that the unpacked "
                                 "kernel ends below kernel.load")
        elif self.zimage.kernel_end > self.load:
            raise BootgenError("the kernel unpacks to 0x0-0x%x, over linux.img; set kernel.load "
                               "to 0x%x or above" % (self.zimage.kernel_end,
                                                     align_up(self.zimage.kernel_end, 1 << 20)))
        if self.zimage.compression != "lz4":
            self.warnings.append("the zImage is compressed with %s, not LZ4 (DC-ARCH-BOOT-010)"
                                 % self.zimage.compression)
        self.bootargs, self.regions = bootargs, regions
        self.layout = {"dtb": (0, len(dtb)), "rootfs": (rootfs_off, len(rootfs)),
                       "zimage": (zimage_off, len(self.zimage.data))}
        data = dtb + bytes(rootfs_off - len(dtb)) + rootfs + self.zimage.data
        return pad(data, ALIGN, 0)
