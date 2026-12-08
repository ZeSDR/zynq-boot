#!/usr/bin/env python3
#
# bootgen.py: builds the Zynq-7000 flash image around zynq-boot, and reads
# one back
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
#   bootgen.py build CONFIG [-o IMAGE] [--cmdline TEXT]
#                                   the flash image from a YAML
#                                   configuration (example.yaml)
#   bootgen.py info IMAGE           its partitions, linux.img's DTB regions,
#                                   the command line
#
# zynq-boot's own boot.bin is the FSBL; behind it come the partition tables,
# the bitstream and linux.img (DTB, cramfs, LZ4 zImage), within the QSPI's 16
# MiB linear window. The image's classes are in helpers/, one module each.

import argparse
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.realpath(__file__)))

from helpers.common import BootgenError                   # noqa: E402
from helpers.config import Config                         # noqa: E402
from helpers.flash_image import FlashImage                # noqa: E402


def build(args):
    """The build command: the flash image of the configuration args.config
    (args.cmdline replacing its command line) written to args.output or the
    configuration's output, then its layout on standard output; warnings
    on standard error. BootgenError when the output is one of its parts."""
    overrides = {"kernel.cmdline": args.cmdline} if args.cmdline is not None else {}
    config = Config(args.config, overrides)
    image = FlashImage(config)
    data = image.build()
    output = args.output or config.output
    # The image never takes the place of one of its parts: the loader's own
    # build and the image may share the name boot.bin.
    inputs = (config.fsbl, config.bitstream, config.dtb, config.zimage, config.rootfs)
    if any(path and os.path.realpath(path) == os.path.realpath(output) for path in inputs):
        raise BootgenError("%s: the output is one of the image's parts" % output)
    with open(output, "wb") as f:
        f.write(data)
    print("%s: 0x%x bytes, ends at 0x%x of the 0x%x-byte window" % (output, len(data), image.end,
                                                                  config.window))
    print_partitions(image.layout)
    t_off, t_size = image.table
    print("  tables at 0x%x, 0x%x bytes" % (t_off, t_size))
    linux = image.linux
    if linux is None:
        print("no kernel: the loader configures the PL and idles")
    else:
        print("linux.img at 0x%08x: %s" % (linux.load, ", ".join(
            "%s +0x%x (0x%x)" % (k, off, size) for k, (off, size) in linux.layout.items() if size)))
        if image.zimage.kernel_end is not None:
            print("  kernel unpacks to 0x8000-0x%x, zImage %s" % (image.zimage.kernel_end,
                                                                image.zimage.compression))
        print("cmdline: " + linux.bootargs)
    for w in image.warnings:
        print("warning: " + w, file=sys.stderr)


def print_partitions(parts):
    """Prints the partitions parts, (name, offset, length, load, entry,
    destination) each, as a table on standard output."""
    print("  %-10s %10s %10s %10s %10s %s" % ("partition", "offset", "length", "load", "entry", "to"))
    for name, offset, length, load, entry, dest in parts:
        print("  %-10s %#10x %#10x %#10x %#10x %s" % (name, offset, length, load, entry, dest))


def info(args):
    """The info command: the partitions, MD5 sums, linux.img's DTB regions
    and command line of the image args.image, on standard output.
    BootgenError when it cannot be read or is no such image."""
    try:
        data = open(args.image, "rb").read()
    except OSError as e:
        raise BootgenError("%s: %s" % (args.image, e))
    found = FlashImage.parse(data)
    print("%s: 0x%x bytes, partitions end at 0x%x" % (args.image, len(data), found["end"]))
    print_partitions(found["partitions"])
    print("  md5: %s" % ", ".join("%s %s" % item for item in found["md5"].items()))
    if "regions" in found:
        for label, address, size, enabled in found["regions"]:
            print("  region %-7s 0x%08x 0x%x%s" % (label, address, size,
                                                  "" if enabled else " (not reserved)"))
        print("  cmdline: %s" % found["bootargs"])


def main(argv=None):
    """Runs bootgen.py with the command line argv (None: sys.argv's);
    returns the exit status, 1 after an error it reports."""
    parser = argparse.ArgumentParser(description="Build or read a Zynq-7000 flash image "
                                                 "around zynq-boot.")
    sub = parser.add_subparsers(dest="command", required=True)
    p = sub.add_parser("build", help="build the flash image from a YAML configuration")
    p.add_argument("config")
    p.add_argument("-o", "--output", help="the image to write (default: the config's output)")
    p.add_argument("--cmdline", help="the kernel command line, instead of the config's")
    p.set_defaults(func=build)
    p = sub.add_parser("info", help="decode and check a flash image")
    p.add_argument("image")
    p.set_defaults(func=info)
    args = parser.parse_args(argv)
    try:
        args.func(args)
    except BootgenError as e:
        print("bootgen.py: %s" % e, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
