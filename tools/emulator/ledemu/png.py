"""Minimal PNG writer (standard library only)."""

from __future__ import annotations

import struct
import zlib
from pathlib import Path

Pixel = tuple[int, int, int]


def write_png(path: str | Path, rows: list[list[Pixel]], scale_x: int = 1, scale_y: int = 1) -> None:
    """Write RGB rows as a PNG. Each pixel becomes a scale_x * scale_y block."""
    if not rows:
        raise ValueError("no rows to write")
    width = len(rows[0]) * scale_x
    raw = bytearray()
    for row in rows:
        line = bytearray(b"\x00")  # filter type 0
        for r, g, b in row:
            line += bytes((r, g, b)) * scale_x
        raw += line * scale_y
    height = len(rows) * scale_y

    def chunk(kind: bytes, data: bytes) -> bytes:
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 9))
    png += chunk(b"IEND", b"")
    Path(path).write_bytes(png)
