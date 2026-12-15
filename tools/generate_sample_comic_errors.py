#!/usr/bin/env python3
"""Generate the comic-archive fatal-enumeration regression fixture.

Produces (relative to the repo root, committed):
  examples/corrupt-comic.cbr - minimal synthetic RAR4 archive: valid main
  header + one ordinary zero-byte `001.jpg` file header followed by a second
  file header carrying FHD_SOLID. libarchive reads the first image entry and
  then returns ARCHIVE_FATAL ("RAR solid archive support unavailable") on the
  second header, which is the regression shape for the old one-page-open bug.

Regenerate with: python tools/generate_sample_comic_errors.py
"""

import os
import struct
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXAMPLES = os.path.join(ROOT, "examples")

RAR4_MARKER = b"Rar!\x1a\x07\x00"


def rar_header(htype, flags, body):
    size = 7 + len(body)
    payload = bytes([htype]) + struct.pack("<HH", flags, size) + body
    crc = zlib.crc32(payload) & 0xFFFF
    return struct.pack("<H", crc) + payload


def file_header(name, flags, pack_size=0, unp_size=0):
    raw_name = name.encode("utf-8")
    body = (
        struct.pack("<II", pack_size, unp_size)
        + bytes([0])                      # host_os
        + struct.pack("<I", 0)            # file_crc
        + struct.pack("<I", 0)            # file_time
        + bytes([20])                     # unp_ver
        + bytes([0x30])                   # method: store
        + struct.pack("<H", len(raw_name))
        + struct.pack("<I", 0)            # file_attr
        + raw_name
    )
    return rar_header(0x74, flags, body)


def main():
    os.makedirs(EXAMPLES, exist_ok=True)
    out = bytearray()
    out += RAR4_MARKER
    # Main header: MHD_SOLID (0x0008) with 6 reserved bytes.
    out += rar_header(0x73, 0x0008, bytes(6))
    # First entry: ordinary stored zero-byte JPEG (no FHD_SOLID).
    out += file_header("001.jpg", 0)
    # Second header only: first 7 bytes with FHD_SOLID (0x0010). libarchive
    # returns ARCHIVE_FATAL immediately after reading these 7 bytes.
    out += struct.pack("<H", 0) + bytes([0x74]) + struct.pack("<HH", 0x0010, 47)
    path = os.path.join(EXAMPLES, "corrupt-comic.cbr")
    with open(path, "wb") as f:
        f.write(out)
    print("wrote", path)


if __name__ == "__main__":
    main()
