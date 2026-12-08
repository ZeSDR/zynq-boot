#
# config.py: bootgen's YAML configuration, checked against its schema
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
# Every key the configuration may hold is in SCHEMA; anything else is an
# error, so a typo fails loudly. File paths are relative to the
# configuration file, unless absolute.

import os

import yaml

from .common import MIB, PAGE, WINDOW, BootgenError, size_value

# key: (required, sub-schema or None)
SCHEMA = {
    "output":    (False, None),
    "fsbl":      (True, None),
    "flash":     (False, {"window": (False, None)}),
    "bitstream": (False, None),
    "kernel":    (False, {"load": (True, None), "dtb": (True, None), "zimage": (True, None),
                         "rootfs": (False, None), "cmdline": (False, None)}),
}


class Config:
    """The configuration of one flash image.

    fsbl, bitstream, dtb, zimage, rootfs  input files (bitstream, rootfs,
                                          and the kernel's without one: None)
    output                                the image to write
    window                                the linear window, the image's limit
    kernel_load                           DDR address of linux.img (the DTB);
                                          None for a bitstream-only image
    cmdline                               kernel command line, or None for
                                          the DTB's own
    """

    def __init__(self, path, overrides=None):
        """Reads the YAML configuration at path, with overrides ({"kernel.cmdline":
        value}) taking the place of its keys. BootgenError when it cannot be
        read or breaks the schema or a limit."""
        self.path = path
        try:
            with open(path) as f:
                raw = yaml.safe_load(f)
        except (OSError, yaml.YAMLError) as e:
            raise BootgenError("%s: %s" % (path, e))
        for key, value in (overrides or {}).items():    # "kernel.cmdline" = "..."
            node, *rest = key.split(".")
            if rest:
                raw.setdefault(node, {})[rest[0]] = value
            else:
                raw[node] = value
        self._check(raw, SCHEMA, "")
        self.base = os.path.dirname(os.path.abspath(path))
        kernel, flash = raw.get("kernel"), raw.get("flash", {})

        self.output = self._file(raw.get("output", "boot.bin"))
        self.fsbl = self._file(raw["fsbl"])
        self.bitstream = self._file(raw["bitstream"]) if raw.get("bitstream") else None
        self.dtb = self.zimage = self.rootfs = self.cmdline = self.kernel_load = None
        if kernel is not None:
            self.dtb = self._file(kernel["dtb"])
            self.zimage = self._file(kernel["zimage"])
            self.rootfs = self._file(kernel["rootfs"]) if kernel.get("rootfs") else None
            self.cmdline = kernel.get("cmdline")
            if self.cmdline is not None and not isinstance(self.cmdline, str):
                raise BootgenError("%s: kernel.cmdline must be a string" % path)
            self.kernel_load = size_value(kernel["load"], "%s: kernel.load" % path)
            if self.kernel_load % PAGE:
                raise BootgenError("%s: kernel.load must be 4 KiB aligned" % path)
        elif self.bitstream is None:
            raise BootgenError("%s: neither a kernel nor a bitstream" % path)
        self.window = size_value(flash.get("window", WINDOW), "%s: flash.window" % path)
        if not 0 < self.window <= WINDOW or self.window % MIB:
            raise BootgenError("%s: flash.window must be whole MiB, at most 0x%x" % (path, WINDOW))

    def _check(self, node, schema, where):
        """Checks the mapping node against schema, where its path of keys for
        the message: no unknown key, every required one. BootgenError on
        the first fault."""
        if not isinstance(node, dict):
            raise BootgenError("%s: %s must be a mapping" % (self.path, where or "the top level"))
        for key in node:
            if key not in schema:
                raise BootgenError("%s: unknown key %s%s" % (self.path, where, key))
        for key, (required, sub) in schema.items():
            if key not in node:
                if required:
                    raise BootgenError("%s: missing key %s%s" % (self.path, where, key))
            elif sub:
                self._check(node[key], sub, where + key + ".")

    def _file(self, name):
        """The path name, ~ expanded, relative to the configuration's directory
        unless absolute."""
        return os.path.join(self.base, os.path.expanduser(str(name)))
