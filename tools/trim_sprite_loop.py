"""Keeps only the first N frames of a portrait (.spr, see main/sprite.h).

Some sprite sheets hold the same loop several times (grimer: 20 frames x 4,
charizard: 24 x 4, the trainers: 12 x 2). The copies differ only by
compression noise, so the first loop looks the same on screen and the file
(and the PSRAM it takes when shown) shrinks to 1/4 or 1/2.

    python -I tools\\trim_sprite_loop.py assets\\sprites\\bin\\grimer.spr 20

Without N it only reports the loop it finds (frame i against i + P).
Rebuild (idf.py build makes build\\sprites.bin) and copy SPRITES.BIN to the
memory card (tools\\copy_to_card.ps1) afterwards.
"""
import struct
import sys


def read(path):
    b = open(path, "rb").read()
    if b[:4] != b"PKS1":
        sys.exit(f"{path}: not a .spr file")
    w, h, n = struct.unpack_from("<HHH", b, 4)
    pc, = struct.unpack_from("<H", b, 12)
    pal_end = 20 + (pc * 3 + 3) // 4 * 4
    offs = list(struct.unpack_from(f"<{n}I", b, pal_end))
    data = pal_end + 4 * n
    return b, w, h, n, pc, pal_end, offs, data


def frame(b, w, h, data, off):
    out = bytearray()
    p = data + off
    while len(out) < w * h:
        c = b[p]
        p += 1
        if c < 0x80:
            out += b[p:p + c + 1]
            p += c + 1
        else:
            out += bytes([b[p]]) * (c - 0x80 + 2)
            p += 1
    return out


def colour_diff(b, pal, f1, f2):
    s = k = 0
    for x, y in zip(f1[::5], f2[::5]):
        if x and y:
            s += sum(abs(b[pal + x * 3 + i] - b[pal + y * 3 + i]) for i in range(3))
            k += 1
    return s / 3 / max(k, 1)


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    path = sys.argv[1]
    b, w, h, n, pc, pal_end, offs, data = read(path)
    if len(sys.argv) < 3:
        frames = [frame(b, w, h, data, o) for o in offs]
        step = colour_diff(b, 20, frames[0], frames[1])
        for p in range(2, n // 2 + 1):
            if n % p == 0:
                d = max(colour_diff(b, 20, frames[i], frames[i + p]) for i in range(0, n - p, max(1, p // 3)))
                if d < 3 and d < step / 2:
                    print(f"{path}: {n} frames = {n // p} x {p} (repeat differs by {d:.1f}, next frame by {step:.1f})")
                    return
        print(f"{path}: {n} frames, no repeated loop")
        return
    keep = int(sys.argv[2])
    if not 1 <= keep < n:
        sys.exit(f"{path}: has {n} frames; keep 1..{n - 1}")
    size = offs[keep]  # the frames are stored in order
    if offs != sorted(offs):
        sys.exit(f"{path}: frames not stored in order")
    out = bytearray(b[:pal_end])
    struct.pack_into("<H", out, 8, keep)
    struct.pack_into("<I", out, 16, size)
    out += struct.pack(f"<{keep}I", *offs[:keep])
    out += b[data:data + size]
    open(path, "wb").write(out)
    print(f"{path}: {n} -> {keep} frames, {len(b)} -> {len(out)} bytes")


if __name__ == "__main__":
    main()
