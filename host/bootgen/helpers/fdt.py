#
# fdt.py: the flattened device tree: parsed, edited where bootgen needs it,
# written back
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
# Just enough of the format (big-endian, version 17) for bootgen's edits:
#   /chosen            bootargs set, linux,initrd-* removed
#   /reserved-memory   one phram region per part of linux.img (dtb, rootfs;
#                      the zimage's documented but disabled)
# Every other node (the flash's partitions among them: the board's), property
# and the memory reservation map are kept as they are. Nodes bootgen wrote
# before are replaced, so its own output can be fed back in.

import struct

from .common import BootgenError, pad

MAGIC = 0xD00DFEED
BEGIN_NODE, END_NODE, PROP, NOP, END = 1, 2, 3, 4, 9
REGION_LABELS = ("dtb", "rootfs", "zimage")


def be32(value):
    """value as a big-endian 32-bit word."""
    return struct.pack(">I", value)


def string(text):
    """text as a NUL-terminated byte string."""
    return text.encode() + b"\0"


class Node:
    """A node: its name, its properties in order ({name: bytes}), its
    children."""

    def __init__(self, name, props=None, children=None):
        """The node name with the properties props ({name: bytes}) and the
        list of nodes children."""
        self.name = name
        self.props = dict(props or {})
        self.children = list(children or [])

    def child(self, name, create=False):
        """The child node named name; with create, one made and appended when
        there is none, else None."""
        node = next((c for c in self.children if c.name == name), None)
        if node is None and create:
            node = Node(name)
            self.children.append(node)
        return node

    def cells(self, name, default):
        """The property name as one big-endian 32-bit number; default without
        it."""
        value = self.props.get(name)
        return struct.unpack(">I", value)[0] if value else default

    def text(self, name):
        """The property name as text, its NULs at the end dropped; None without
        it."""
        value = self.props.get(name)
        return value.rstrip(b"\0").decode() if value is not None else None

    def compatible(self):
        """The strings of the property compatible, a list."""
        return [s.decode() for s in self.props.get("compatible", b"").split(b"\0") if s]

    def walk(self):
        """Yields this node, then every node below it, depth first."""
        yield self
        for c in self.children:
            yield from c.walk()


class DeviceTree:
    """A parsed DTB: root, reservations, boot_cpu."""

    def __init__(self, blob, what="DTB"):
        """Parses blob, a flattened device tree of version 16 or later; what
        names it in a message. BootgenError when it is none or has a bad
        token."""
        self.what = what
        if len(blob) < 40 or struct.unpack_from(">I", blob)[0] != MAGIC:
            raise BootgenError("%s: not a flattened device tree" % what)
        _, _, off_struct, off_strings, off_rsv, version, _, self.boot_cpu = \
            struct.unpack_from(">8I", blob)
        if version < 16:
            raise BootgenError("%s: version %d too old" % (what, version))
        self.reservations, pos = [], off_rsv
        while True:
            entry = struct.unpack_from(">QQ", blob, pos)
            pos += 16
            if entry == (0, 0):
                break
            self.reservations.append(entry)

        def cstring(start):
            """The NUL-terminated string at start in the blob."""
            return blob[start:blob.index(b"\0", start)].decode()

        stack, self.root, pos = [], None, off_struct
        while True:
            (token,) = struct.unpack_from(">I", blob, pos)
            pos += 4
            if token == BEGIN_NODE:
                node = Node(cstring(pos))
                pos = (pos + len(node.name.encode()) + 1 + 3) & ~3
                if stack:
                    stack[-1].children.append(node)
                else:
                    self.root = node
                stack.append(node)
            elif token == PROP:
                length, name_off = struct.unpack_from(">II", blob, pos)
                stack[-1].props[cstring(off_strings + name_off)] = blob[pos + 8:pos + 8 + length]
                pos = (pos + 8 + length + 3) & ~3
            elif token == END_NODE:
                stack.pop()
            elif token == END:
                break
            elif token != NOP:
                raise BootgenError("%s: bad token 0x%x" % (what, token))
        self.address_cells = self.root.cells("#address-cells", 2)
        self.size_cells = self.root.cells("#size-cells", 1)

    def build(self):
        """The tree as a version 17 blob."""
        structure, strings, offsets = bytearray(), bytearray(), {}

        def emit(node):
            """Appends node and its children to the structure block, its
            properties' names to the strings block."""
            structure.extend(be32(BEGIN_NODE) + pad(string(node.name), 4, 0))
            for name, value in node.props.items():
                if name not in offsets:
                    offsets[name] = len(strings)
                    strings.extend(string(name))
                structure.extend(struct.pack(">III", PROP, len(value), offsets[name]))
                structure.extend(pad(value, 4, 0))
            for c in node.children:
                emit(c)
            structure.extend(be32(END_NODE))

        emit(self.root)
        structure.extend(be32(END))
        rsvmap = b"".join(struct.pack(">QQ", *r) for r in self.reservations) + bytes(16)
        off_struct = 40 + len(rsvmap)
        off_strings = off_struct + len(structure)
        header = struct.pack(">10I", MAGIC, off_strings + len(strings), off_struct, off_strings,
                             40, 17, 16, self.boot_cpu, len(strings), len(structure))
        return header + rsvmap + bytes(structure) + bytes(strings)

    # --- reg values ------------------------------------------------------

    @staticmethod
    def reg(address, size, address_cells, size_cells):
        """A reg value of address and size in address_cells and size_cells
        big-endian words (1 or 2 each)."""
        def cells(value, n):
            """value in n big-endian words."""
            return struct.pack(">%dI" % n, *([value >> 32] if n == 2 else []), value & 0xFFFFFFFF)
        return cells(address, address_cells) + cells(size, size_cells)

    @staticmethod
    def unreg(value, address_cells, size_cells):
        """The (address, size) of the reg value, in address_cells and
        size_cells big-endian words."""
        words = struct.unpack(">%dI" % (len(value) // 4), value)
        number = lambda ws: sum(w << (32 * (len(ws) - 1 - i)) for i, w in enumerate(ws))
        return number(words[:address_cells]), number(words[address_cells:address_cells + size_cells])

    # --- /chosen ---------------------------------------------------------

    def bootargs(self):
        """/chosen's bootargs; None without them."""
        chosen = self.root.child("chosen")
        return chosen.text("bootargs") if chosen else None

    def set_bootargs(self, bootargs):
        """bootargs set; initrd entries removed (nothing in linux.img is
        one, and stale ones would make the kernel take memory as one)."""
        chosen = self.root.child("chosen", create=True)
        for name in ("linux,initrd-start", "linux,initrd-end"):
            chosen.props.pop(name, None)
        chosen.props["bootargs"] = string(bootargs)

    # --- /reserved-memory -------------------------------------------------

    def set_regions(self, regions):
        """regions: (label, address, size, enabled). An enabled region is a
        phram region, kept from the page allocator, mapped cached and
        offered as an MTD device with its label; a disabled one only
        documents the memory, which the kernel then uses freely."""
        ac, sc = self.address_cells, self.size_cells
        if ac not in (1, 2) or sc not in (1, 2):
            raise BootgenError("%s: unsupported #address-cells/#size-cells" % self.what)
        ours = lambda n: n.name.split("@")[0] in REGION_LABELS
        self.root.children = [c for c in self.root.children if not ours(c)]
        reserved = self.root.child("reserved-memory")
        if reserved is None:
            reserved = Node("reserved-memory", {"#address-cells": be32(ac), "#size-cells": be32(sc),
                                                "ranges": b""})
            self.root.children.append(reserved)
        elif (reserved.cells("#address-cells", 2), reserved.cells("#size-cells", 1)) != (ac, sc):
            raise BootgenError("%s: /reserved-memory's cell sizes differ from the root's" % self.what)
        reserved.children = [c for c in reserved.children if not ours(c)]
        for label, address, size, enabled in regions:
            props = {"compatible": string("phram"), "reg": self.reg(address, size, ac, sc),
                     "label": string(label)}
            if not enabled:
                props["status"] = string("disabled")
            reserved.children.append(Node("%s@%x" % (label, address), props))

    def regions(self):
        """The regions of linux.img in /reserved-memory, (label, address, size,
        enabled) each, in the tree's order."""
        reserved = self.root.child("reserved-memory")
        out = []
        for c in reserved.children if reserved else []:
            if c.name.split("@")[0] in REGION_LABELS:
                address, size = self.unreg(c.props["reg"], self.address_cells, self.size_cells)
                out.append((c.text("label"), address, size, c.text("status") != "disabled"))
        return out
