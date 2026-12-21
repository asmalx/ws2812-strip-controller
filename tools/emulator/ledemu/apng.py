"""Animated PNG (APNG) of the strip. Standard library only.

APNG plays in all current web browsers, also in a README on GitHub.
"""

from __future__ import annotations

import struct
import zlib
from pathlib import Path

Pixel = tuple[int, int, int]

BACKGROUND = (16, 16, 16)
MAX_FPS = 50  # browsers play shorter frame delays too slowly


def _led_mask(led_px: int, gap: int) -> list[list[bool]]:
    """Round LED shape in a (led_px + gap) square cell: True = LED pixel."""
    cell = led_px + gap
    centre = (led_px - 1) / 2
    radius2 = (led_px / 2 + 0.3) ** 2
    return [[x < led_px and y < led_px and (x - centre) ** 2 + (y - centre) ** 2 <= radius2
             for x in range(cell)] for y in range(cell)]


def strip_image(colors: list[Pixel], led_px: int = 8, gap: int = 2) -> list[bytes]:
    """Draw one frame of the strip: a row of round LEDs. Returns RGB scan lines."""
    bg = bytes(BACKGROUND)
    lines = []
    for mask_row in _led_mask(led_px, gap):
        line = bytearray()
        for color in colors:
            pixel = bytes(color)
            for inside in mask_row:
                line += pixel if inside else bg
        lines.append(bytes(line))
    return lines


def _chunk(kind: bytes, data: bytes) -> bytes:
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))


def write_apng(path: str | Path, frames: list[list[bytes]], delay_ms: int) -> None:
    """Write frames (lists of RGB scan lines, all the same size) as a looping APNG."""
    if not frames:
        raise ValueError("no frames to write")
    height, width = len(frames[0]), len(frames[0][0]) // 3

    png = b"\x89PNG\r\n\x1a\n"
    png += _chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
    png += _chunk(b"acTL", struct.pack(">II", len(frames), 0))  # 0 = loop forever
    seq = 0  # fcTL and fdAT chunks share one sequence counter
    for i, lines in enumerate(frames):
        # Frame control: full size, at (0, 0), delay = delay_ms / 1000 s, no dispose or blend.
        png += _chunk(b"fcTL", struct.pack(">IIIIIHHBB", seq, width, height, 0, 0,
                                           delay_ms, 1000, 0, 0))
        seq += 1
        data = zlib.compress(b"".join(b"\x00" + line for line in lines), 9)
        if i == 0:
            png += _chunk(b"IDAT", data)  # the first frame is also the still image
        else:
            png += _chunk(b"fdAT", struct.pack(">I", seq) + data)
            seq += 1
    png += _chunk(b"IEND", b"")
    Path(path).write_bytes(png)
