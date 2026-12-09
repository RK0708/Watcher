"""Packs the portrait sprites (assets/sprites/bin/*.spr) into one image for
the "storage" flash partition.

    python tools/pack_sprites.py <out.bin> <max_size> <file.spr>...

Called by the build (CMakeLists.txt) to produce build/sprites.bin, which
tools/flash_app.ps1 writes to the storage partition. The firmware maps the
partition and looks sprites up by id (the .spr file name without extension).

Pack layout, little-endian (see main/sprite_store.c):
    0   char[4]  magic "PKSP"
    4   u32      version (1)
    8   u32      sprite count
    12  u32      total size of the pack in bytes
    16  entries, 32 bytes each: char id[24] (NUL padded), u32 offset, u32 size
    ..  the .spr files, each starting at a 4-byte aligned offset
"""
import os
import struct
import sys

MAGIC = b"PKSP"
VERSION = 1
ID_LEN = 24
SPR_MAGIC = b"PKS1"


def main() -> int:
    out_path = sys.argv[1]
    max_size = int(sys.argv[2], 0)
    files = sorted(sys.argv[3:], key=lambda p: os.path.basename(p))

    entries = []
    for path in files:
        sid = os.path.splitext(os.path.basename(path))[0]
        if len(sid.encode()) >= ID_LEN:
            raise SystemExit(f"sprite id too long (max {ID_LEN - 1} bytes): {sid}")
        with open(path, "rb") as f:
            blob = f.read()
        if blob[:4] != SPR_MAGIC:
            raise SystemExit(f"{path}: not a .spr file")
        entries.append((sid, blob))

    header_size = 16 + 32 * len(entries)
    offset = (header_size + 3) & ~3
    table = b""
    body = bytearray(offset - header_size)
    for sid, blob in entries:
        table += struct.pack("<24sII", sid.encode(), offset, len(blob))
        body += blob
        pad = (-len(blob)) % 4
        body += b"\0" * pad
        offset += len(blob) + pad

    total = offset
    if total > max_size:
        raise SystemExit(f"sprite pack is {total} bytes, larger than the storage partition ({max_size})")

    data = struct.pack("<4sIII", MAGIC, VERSION, len(entries), total) + table + bytes(body)
    assert len(data) == total
    os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)
    with open(out_path, "wb") as f:
        f.write(data)
    print(f"sprites.bin: {len(entries)} sprites, {total:,} bytes ({total * 100 // max_size}% of storage)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
