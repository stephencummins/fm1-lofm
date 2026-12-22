#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The record store's side of the crate (app/crate.c): a record's file as the SysEx frames that put it in a slot.

  crate.py frames SLOT FILE.lfr        the frames, a line each (hex)
  crate.py test OUT.txt DIR            app/tests/store.txt: the simulator's script, from the records in DIR
  crate.py bare FILE.lfr OUT.lfr       the record without its cover (for the tests)
  crate.py spoil FILE.lfr OUT.lfr      its smooth cover broken off half way, the sum right (for the tests)

The record store's page does the same in the browser; this is its reference, and the tests' tool."""
import os, struct, sys, zlib

HEAD = "F0 7D 4C 52"
CHUNK = 448                                    # a frame's bytes of the file: 512 as sent


def hx(bs):
    return " ".join(f"{b:02X}" for b in bs)


def n2(v):
    return [v >> 7 & 0x7F, v & 0x7F]


def n5(v):
    return [v >> 28 & 0x7F, v >> 21 & 0x7F, v >> 14 & 0x7F, v >> 7 & 0x7F, v & 0x7F]


def eight_for_seven(raw):
    out = []
    for i in range(0, len(raw), 7):
        g = raw[i:i + 7]
        out.append(sum((b >> 7) << k for k, b in enumerate(g)))
        out += [b & 0x7F for b in g]
    return out


def crc_of(rec):
    return struct.unpack("<I", rec[8:12])[0]


def begin(slot, rec):
    return f"{HEAD} 03 {hx([slot] + n2(len(rec)) + n5(crc_of(rec)))} F7"


def data(slot, rec):
    for off in range(0, len(rec), CHUNK):
        part = rec[off:off + CHUNK]
        yield off + len(part), f"{HEAD} 04 {hx([slot] + n2(off) + eight_for_seven(part))} F7"


def end(slot):
    return f"{HEAD} 05 {slot:02X} F7"


def fnv(name):
    h = 2166136261
    for c in name.encode():
        h = ((h ^ c) * 16777619) & 0xFFFFFFFF
    return h & 0x7FFFFFFF


def name_of(rec):
    at = struct.unpack("<H", rec[32:34])[0]
    return rec[at:rec.index(b"\0", at)].decode()


def put(o, slot, rec, result="00", upto=None):
    """the script's lines for one file into one slot; upto: stop after that many bytes (a transfer cut short)"""
    o += [f"sysex_out", f"sysex {begin(slot, rec)}", "wait 60", f"expect_sysex {HEAD} 43 {slot:02X} 00 F7"]
    for nxt, frame in data(slot, rec):
        o += ["sysex_out", f"sysex {frame}", "wait 12", f"expect_sysex {HEAD} 44 {hx([slot] + n2(nxt))} F7"]
        if upto is not None and nxt >= upto:
            break
    o += ["sysex_out", f"sysex {end(slot)}", "wait 12", f"expect_sysex {HEAD} 45 {slot:02X} {result} F7"]


def bare(rec):
    """the record's file with its cover taken off (the cover is the last thing in it)"""
    at = struct.unpack("<H", rec[40:42])[0]
    if not at:
        return rec
    b = bytearray(rec[:at])
    b[40:42] = b"\0\0"
    b[4:6] = struct.pack("<H", len(b))
    b[8:12] = struct.pack("<I", zlib.crc32(bytes(b[12:])) & 0xFFFFFFFF)
    return bytes(b)


def spoil(rec):
    """the record's file with its smooth cover ending half way: nothing the reader can see from the front"""
    b = bytearray(rec)
    at = struct.unpack("<H", b[40:42])[0]
    assert b[at:at + 2] == b"JP", "it has no smooth cover"
    half = at + 4 + struct.unpack("<H", b[at + 2:at + 4])[0] // 2
    b[half:half + 2] = b"\xff\xd9"
    b[8:12] = struct.pack("<I", zlib.crc32(bytes(b[12:])) & 0xFFFFFFFF)
    return bytes(b)


def test(out, d):
    rec = {f[:2]: open(os.path.join(d, f), "rb").read() for f in sorted(os.listdir(d)) if f.endswith(".lfr")}
    holy, jazz, lucy, mid = rec["08"], rec["90"], rec["02"], rec["01"]
    o = ["# The record store and the crate, in the simulator. Made by tools/crate.py test: do not edit.",
         "wait 600", "expect records 0", "expect tracks 1", "expect store 0",
         "# nothing is written before the store is opened",
         "sysex_out", f"sysex {begin(0, holy)}", "wait 20", f"expect_sysex {HEAD} 43 00 05 F7",
         "# the store opens: the needle lifts, and stays up",
         "tap PLAY", "wait 300", "expect playing 1",
         "sysex_out", f"sysex {HEAD} 01 F7", "wait 30", f"expect_sysex {HEAD} 41 01 20 F7", "expect store 1", "expect playing 0",
         "tap PLAY", "wait 50", "expect playing 0",
         "# O Holy Night into slot 0, Ice Jazz into slot 5, Snowflake Lucy into slot 31"]
    put(o, 0, holy); put(o, 5, jazz); put(o, 31, lucy)
    o += ["# what a slot holds", "sysex_out", f"sysex {HEAD} 02 05 F7", "wait 12",
          f"expect_sysex {HEAD} 42 05 01 {hx(n5(crc_of(jazz)) + n2(len(jazz)) + list(name_of(jazz).encode()))} F7",
          "sysex_out", f"sysex {HEAD} 02 04 F7", "wait 12", f"expect_sysex {HEAD} 42 04 00 F7",
          "# the same file again is not sent again", "sysex_out", f"sysex {begin(5, jazz)}", "wait 20", f"expect_sysex {HEAD} 43 05 02 F7",
          "# a transfer cut short leaves no record", ]
    put(o, 7, mid, result="13", upto=CHUNK)
    bad = bytearray(mid); bad[len(bad) // 2] ^= 0x04
    o += ["# a file with one bit wrong is refused (its sum), and one with a made-up tempo and a right sum (its header)"]
    put(o, 8, bytes(bad), result="0D")
    bad = bytearray(mid); bad[20:24] = struct.pack("<f", 5000.0); bad[8:12] = struct.pack("<I", zlib.crc32(bytes(bad[12:])))
    put(o, 9, bytes(bad), result="0E")
    o += ["# a slot past the last is not answered, and a frame out of turn stops the transfer",
          "sysex_out", f"sysex {begin(3, mid)}", "wait 60", f"expect_sysex {HEAD} 43 03 00 F7",
          "sysex_out", f"sysex {HEAD} 04 03 {hx(n2(100) + eight_for_seven(mid[100:200]))} F7", "wait 12", f"expect_sysex {HEAD} 44 03 7F 7F F7",
          "# the store closes: three records, in the slots' order, the first chosen",
          "sysex_out", f"sysex {HEAD} 07 F7", "wait 30", f"expect_sysex {HEAD} 47 03 F7",
          "expect store 0", "expect records 3", "expect tracks 3", f"expect name {fnv(name_of(holy))}",
          "# its cover is the picture",
          "wait 200", "expect cover 1", "shot store-sleeve.png",
          "tap PLAY", "wait 4000", "expect playing 1", "expect bar >0", "expect cover 1", "wav store-holy.wav", "shot store-holy.png",
          "turn PRESET 1", "wait 600", f"expect name {fnv(name_of(jazz))}", "expect bar <1",
          "turn PRESET 1", "wait 600", f"expect name {fnv(name_of(lucy))}", "turn PRESET 1", "wait 600", f"expect name {fnv(name_of(holy))}",
          "# they are still there after a restart", "tap PLAY", "wait 100", "expect playing 0", "reboot", "wait 600", "expect records 3", f"expect name {fnv(name_of(holy))}",
          "# a slot emptied, another filled, with a record playing when the store opens",
          "turn PRESET 1", "tap PLAY", "wait 1500", "expect playing 1",
          "sysex_out", f"sysex {HEAD} 01 F7", "wait 30", f"expect_sysex {HEAD} 41 01 20 F7",
          "sysex_out", f"sysex {HEAD} 06 00 F7", "wait 20", f"expect_sysex {HEAD} 46 00 00 F7"]
    put(o, 1, mid)
    o += ["sysex_out", f"sysex {HEAD} 07 F7", "wait 30", f"expect_sysex {HEAD} 47 03 F7", f"expect name {fnv(name_of(mid))}",
          "tap PLAY", "wait 5000", "expect playing 1", "expect bar >0", "tap PLAY", "wait 100",
          "# a store that goes quiet is closed for it", "sysex_out", f"sysex {HEAD} 01 F7", "wait 30", "expect store 1",
          "wait 4200", "expect store 0", "expect records 3",
          "# every slot emptied: the firmware's own record again",
          "sysex_out", f"sysex {HEAD} 01 F7", "wait 30"]
    for s in (1, 5, 31):
        o += ["sysex_out", f"sysex {HEAD} 06 {s:02X} F7", "wait 20", f"expect_sysex {HEAD} 46 {s:02X} 00 F7"]
    o += [f"sysex {HEAD} 07 F7", "wait 30", "expect records 0", "expect tracks 1", f"expect name {fnv('FIRST PRESSING')}", "tap PLAY", "wait 5000", "expect playing 1", "expect bar >0"]
    open(out, "w").write("\n".join(o) + "\n")


if __name__ == "__main__":
    if len(sys.argv) == 4 and sys.argv[1] == "frames":
        r = open(sys.argv[3], "rb").read()
        print(begin(int(sys.argv[2]), r))
        for _, f in data(int(sys.argv[2]), r):
            print(f)
        print(end(int(sys.argv[2])))
    elif len(sys.argv) == 4 and sys.argv[1] == "bare":
        open(sys.argv[3], "wb").write(bare(open(sys.argv[2], "rb").read()))
    elif len(sys.argv) == 4 and sys.argv[1] == "spoil":
        open(sys.argv[3], "wb").write(spoil(open(sys.argv[2], "rb").read()))
    elif len(sys.argv) == 4 and sys.argv[1] == "test":
        test(sys.argv[2], sys.argv[3])
    else:
        sys.exit(__doc__)
