# Convert the pendant's PNG images in data/ to raw pixel files (.raw) that
# the firmware draws straight from LittleFS, a few rows at a time.
#
# Why: decoding a PNG on the pendant takes one ~43 KB block of RAM (the
# inflate window and tables in LovyanGFX's pngle), which drops free memory
# to a few KB and can starve Wi-Fi / ESP-NOW. A raw file needs only a small
# row buffer. See drawRawFile() in src/SystemArduino.cpp.
#
# Run after adding or changing an image, then upload the filesystem:
#     python tools/png2raw.py
#     pio run -e cyddial -t uploadfs
#
# Standard library only (no Pillow needed); the PlatformIO Python works.
#
# File format, little-endian:
#   bytes 0-1  'R' 'W'
#   byte  2    format: 1 = RGB332 (1 byte/pixel), 2 = RGB565 (2 bytes/pixel),
#              3 = 16-colour palette (4 bits/pixel)
#   byte  3    0 (reserved)
#   bytes 4-5  width
#   bytes 6-7  height
#   format 3 only: 16 palette entries, 3 bytes each (R, G, B); entry 0 is
#              black. Then the indices, 2 pixels per byte (high nibble
#              first), (width + 1) / 2 bytes per row.
#   formats 1, 2: width * height pixels, row by row
#
# Pixels are alpha-blended over black, as the firmware drew the PNGs (the
# menu icons into black-filled sprites; the on-screen buttons are opaque out
# to the black outside their fill circle). Black is drawn as transparent for
# the icons, as before.
#
# The on-screen buttons (WIDE below) -> RGB565: drawn straight to the 16-bit
# display. Other images go onto the 8-bit canvas: 16-colour palette when
# they have 16 colours or fewer (the menu icons), else RGB332.
# fluid_dial.png (start-up logo) stays a PNG: it is drawn once at power-on,
# before Wi-Fi starts, when there is plenty of memory.

import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pngread import read_png  # noqa: E402

SKIP = {"fluid_dial.png"}

# The on-screen buttons, drawn straight to the 16-bit display (RGB565).
# Everything else is drawn onto the 8-bit canvas (RGB332), including the
# pink Jog Rate button.
WIDE = {"purple_button.png", "orange_button.png", "green_button.png", "blue_button.png", "red_button.png",
        "yellow_button.png"}


def blend(c, a):
    return (c * a + 127) // 255


def rgb332(r, g, b):
    # as lgfx::color332()
    return (r & 0xE0) | ((g >> 3) & 0x1C) | (b >> 6)


def rgb565(r, g, b):
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def convert(src, dst):
    w, h, px = read_png(src)
    wide = os.path.basename(src) in WIDE
    blended = [(blend(r, a), blend(g, a), blend(b, a)) for r, g, b, a in px]
    if wide:
        out = bytearray(b"RW" + bytes([2, 0]) + struct.pack("<HH", w, h))
        for r, g, b in blended:
            out += struct.pack("<H", rgb565(r, g, b))
        fmt = "RGB565"
    else:
        c332 = [rgb332(r, g, b) for r, g, b in blended]
        colours = sorted(set(c332) - {0})
        if len(colours) <= 15:
            # 16-colour palette, index 0 = black (transparent). The pendant
            # keeps menu icons in 4-bit sprites: half the RAM of RGB332, and
            # the same pixels (the canvas is RGB332 anyway).
            pal = [0] + colours + [0] * (15 - len(colours))
            index = {c: i for i, c in enumerate(pal) if i == 0 or c}
            out = bytearray(b"RW" + bytes([3, 0]) + struct.pack("<HH", w, h))
            for c in pal:  # RGB888, the RGB332 colour widened
                out += bytes([c & 0xE0, (c << 3) & 0xE0, (c & 0x03) << 6])
            for y in range(h):
                row = [index[c] for c in c332[y * w:(y + 1) * w]]
                if w & 1:
                    row.append(0)
                for i in range(0, len(row), 2):
                    out.append((row[i] << 4) | row[i + 1])  # high nibble first
            fmt = "4-bit, %d colours" % (len(colours) + 1)
        else:
            out = bytearray(b"RW" + bytes([1, 0]) + struct.pack("<HH", w, h))
            out += bytes(c332)
            fmt = "RGB332"
    with open(dst, "wb") as f:
        f.write(out)
    return w, h, fmt, len(out)


def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    data = os.path.join(root, "data")
    for name in sorted(os.listdir(data)):
        if not name.endswith(".png") or name in SKIP:
            continue
        src = os.path.join(data, name)
        dst = os.path.join(data, name[:-4] + ".raw")
        w, h, fmt, size = convert(src, dst)
        print("%-20s -> %-20s %3dx%-3d %-18s %6d bytes" % (name, os.path.basename(dst), w, h, fmt, size))


if __name__ == "__main__":
    main()
