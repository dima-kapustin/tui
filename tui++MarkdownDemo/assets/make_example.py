"""Generates example.bmp: a small 24-bit BMP the Markdown demo embeds."""

import struct
from pathlib import Path

WIDTH, HEIGHT = 320, 160
ROW_SIZE = ((WIDTH * 3 + 3) // 4) * 4


def pixel(x, y):
    # A blue-to-teal background with a warm checker and a bright diagonal, so
    # the sixel image is clearly visible on any terminal background.
    blue = 40 + (x * 120) // (WIDTH - 1)
    green = 30 + (y * 150) // (HEIGHT - 1)
    red = 20 + ((x + y) * 40) // (WIDTH + HEIGHT - 2)
    if (x // 32 + y // 32) % 2 == 0:
        red = min(255, red + 120)
        green = min(255, green + 60)
    if abs(x - y * 2) < 3:
        red = green = blue = 235
    return red, green, blue


rows = []
for y in range(HEIGHT - 1, -1, -1):
    row = bytearray()
    for x in range(WIDTH):
        r, g, b = pixel(x, y)
        row += bytes((b, g, r))
    row += bytes(ROW_SIZE - WIDTH * 3)
    rows.append(bytes(row))

pixels = b"".join(rows)
header = struct.pack("<2sIHHI", b"BM", 54 + len(pixels), 0, 0, 54)
dib = struct.pack(
    "<IiiHHIIiiII",
    40, WIDTH, HEIGHT, 1, 24, 0, len(pixels), 2835, 2835, 0, 0,
)
with open(Path(__file__).parent / "example.bmp", "wb") as out:
    out.write(header + dib + pixels)
