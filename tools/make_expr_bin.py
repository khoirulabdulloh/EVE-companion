"""Pack expression images into the raw `expr` flash partition image.

Usage:  python tools/make_expr_bin.py [assets/expressions] [out/expr.bin]
Needs:  pip install pillow

Layout (must match firmware/main/src/expressions.h):
  0x00000  header (64 KB page): "NXPR", version, count, then 10 x {name[16], frames, pad[3]}
  0x10000  frame slots, 0x30000 bytes each; slot = expression * 5 + frame
Each frame is 320x240 RGB565, little-endian (native uint16), 153600 bytes.
Flashing: esptool write_flash 0x310000 out/expr.bin
"""
import struct
import sys
from pathlib import Path

from PIL import Image

W, H = 320, 240
MAX_EXPR, MAX_FRAMES = 10, 5
HEADER_BYTES = 0x10000
SLOT_BYTES = 0x30000


def rgb565(img: Image.Image) -> bytes:
    out = bytearray()
    for r, g, b in img.convert("RGB").getdata():
        out += struct.pack("<H", ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3))
    return bytes(out)


def main() -> None:
    src = Path(sys.argv[1] if len(sys.argv) > 1 else "assets/expressions")
    dst = Path(sys.argv[2] if len(sys.argv) > 2 else "out/expr.bin")
    folders = sorted(p for p in src.iterdir() if p.is_dir())
    if not folders:
        sys.exit(f"No expression folders in {src}")
    if len(folders) > MAX_EXPR:
        sys.exit(f"{len(folders)} expressions, max is {MAX_EXPR}")

    entries, slots = [], {}
    for e, folder in enumerate(folders):
        name = folder.name.encode("ascii")
        if len(name) > 15:
            sys.exit(f"Name too long (max 15): {folder.name}")
        images = sorted(p for p in folder.iterdir() if p.suffix.lower() == ".png")
        if not 1 <= len(images) <= MAX_FRAMES:
            sys.exit(f"{folder.name}: needs 1-{MAX_FRAMES} PNG frames, found {len(images)}")
        for f, path in enumerate(images):
            img = Image.open(path)
            if img.size != (W, H):
                sys.exit(f"{path}: size {img.size}, expected {(W, H)}")
            slots[e * MAX_FRAMES + f] = rgb565(img)
        entries.append((name, len(images)))

    header = bytearray(b"NXPR" + struct.pack("<BBH", 1, len(entries), 0))
    for i in range(MAX_EXPR):
        name, frames = entries[i] if i < len(entries) else (b"", 0)
        header += name.ljust(16, b"\0") + struct.pack("<B3x", frames)
    blob = bytearray(HEADER_BYTES)
    blob[: len(header)] = header
    for slot, data in sorted(slots.items()):
        end = HEADER_BYTES + (slot + 1) * SLOT_BYTES
        blob.extend(b"\0" * (end - len(blob)))
        start = HEADER_BYTES + slot * SLOT_BYTES
        blob[start : start + len(data)] = data

    dst.parent.mkdir(parents=True, exist_ok=True)
    dst.write_bytes(blob)
    print(f"{len(entries)} expressions, {len(slots)} frames, {len(blob)} bytes -> {dst}")


if __name__ == "__main__":
    main()
