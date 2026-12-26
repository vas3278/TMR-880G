"""Encode the host-rendered RGB565 snapshots losslessly as portable PNG."""
from pathlib import Path
import hashlib
import struct
import sys
import zlib

def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

src, out = map(Path, sys.argv[1:])
frames = sorted(src.glob("frame-*.ppm"))
assert frames
seen = {}
for f in frames:
    header = b"P6\n240 320\n255\n"
    ppm = f.read_bytes()
    assert ppm.startswith(header) and len(ppm) == len(header) + 240 * 320 * 3
    rgb = ppm[len(header):]
    digest = hashlib.sha256(rgb).digest()
    if digest in seen:
        raise ValueError(f"Duplicate snapshot: {f.name} == {seen[digest]}")
    seen[digest] = f.name
    scanlines = b"".join(b"\x00" + rgb[y:y+720] for y in range(0, len(rgb), 720))
    png = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">2I5B", 240, 320, 8, 2, 0, 0, 0))
           + chunk(b"IDAT", zlib.compress(scanlines, 9)) + chunk(b"IEND", b""))
    (out / f.with_suffix(".png").name).write_bytes(png)
print(f"Rendered {len(frames)} production C frames to {out}")
