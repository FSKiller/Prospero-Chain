"""Draw the original Prospero Chain icon with only the Python standard library."""

from __future__ import annotations

import math
import struct
import zlib
from pathlib import Path


SIZE = 512
OUT = Path(__file__).resolve().parent.parent / "sce_sys/icon0.png"


def blend(base: tuple[int, int, int], ink: tuple[int, int, int], alpha: float) -> tuple[int, int, int]:
    return tuple(round(a * (1 - alpha) + b * alpha) for a, b in zip(base, ink))


def ring(x: float, y: float, cx: float, cy: float, angle: float) -> float:
    dx, dy = x - cx, y - cy
    c, s = math.cos(angle), math.sin(angle)
    u, v = c * dx + s * dy, -s * dx + c * dy
    # Distance to a thick, tilted elliptical chain link.
    d = math.sqrt((u / 97) ** 2 + (v / 58) ** 2)
    return max(0.0, min(1.0, (0.25 - abs(d - 1.0)) * 14))


def chunk(kind: bytes, data: bytes) -> bytes:
    body = kind + data
    return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body))


def main() -> None:
    rows = bytearray()
    for y in range(SIZE):
        rows.append(0)
        for x in range(SIZE):
            radial = min(1.0, math.hypot(x - 256, y - 256) / 370)
            color = (round(7 + 7 * (1 - radial)), round(16 + 17 * (1 - radial)),
                     round(35 + 29 * (1 - radial)))
            a = ring(x, y, 202, 249, -math.pi / 4)
            b = ring(x, y, 310, 263, -math.pi / 4)
            color = blend(color, (36, 211, 233), a)
            color = blend(color, (236, 248, 255), b)
            rows.extend((*color, 255))
    png = (b"\x89PNG\r\n\x1a\n" +
           chunk(b"IHDR", struct.pack(">IIBBBBB", SIZE, SIZE, 8, 6, 0, 0, 0)) +
           chunk(b"IDAT", zlib.compress(bytes(rows), 9)) + chunk(b"IEND", b""))
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_bytes(png)
    print(OUT)


if __name__ == "__main__":
    main()
