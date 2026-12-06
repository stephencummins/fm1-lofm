#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The firmware's answer to "which firmware is this?" (app/crate.c, 08), as the simulator sent it (app/tests/who.txt)."""
import re, sys

b = open(sys.argv[1], "rb").read()
bad = []
if not (len(b) >= 14 and b[:5] == bytes([0xF0, 0x7D, 0x4C, 0x52, 0x48]) and b[-1] == 0xF7 and b.count(0xF0) == 1):
    sys.exit(f"FAIL who: not one answer of 48: {b.hex(' ')}")
body = b[5:-1]
build = 0
for x in body[2:7]:
    build = build << 7 | x
name = body[7:].decode("ascii")
if any(x > 0x7F for x in body): bad.append("a byte over 7F")
if body[0] != 1: bad.append(f"version {body[0]}")
if body[1] != 32: bad.append(f"{body[1]} slots")
if not 0 < build <= 0xFFFFFFFF: bad.append(f"build {build:#x}")
if not re.fullmatch(r"LO-FM (DEV|\d{1,2}\.\d{1,2}(\.\d{1,2})?(-[A-Z0-9]+)?)", name): bad.append(f"name {name!r}")
print(f"FAIL who: {', '.join(bad)}" if bad else f"who: {name}, build {build:08X}")
sys.exit(1 if bad else 0)
