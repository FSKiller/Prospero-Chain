"""Read-only NSO segment probe using the system LZ4 library."""
import ctypes
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
raw = (ROOT / "build/extracted/v101/exefs/main").read_bytes()
assert raw[:4] == b"NSO0"
lib = ctypes.CDLL("liblz4.so.1")
lib.LZ4_decompress_safe.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_int, ctypes.c_int]
lib.LZ4_decompress_safe.restype = ctypes.c_int
flags = struct.unpack_from("<I", raw, 0xC)[0]
segments = []
for i in range(3):
    file_off, mem_off, size = struct.unpack_from("<III", raw, 0x10 + i * 0x10)
    compressed = struct.unpack_from("<I", raw, 0x60 + i * 4)[0]
    src = raw[file_off:file_off + compressed]
    if flags & (1 << i):
        out = ctypes.create_string_buffer(size)
        n = lib.LZ4_decompress_safe(src, out, len(src), size)
        assert n == size, (i, n, size)
        data = out.raw
    else:
        data = src
    print("segment", i, hex(mem_off), len(data))
    segments.append((mem_off, data))
if "--elf" in sys.argv:
    base = 0x7000000000
    offsets = [0x1000]
    for _, data in segments[:-1]:
        offsets.append((offsets[-1] + len(data) + 0xFFF) & ~0xFFF)
    image = bytearray(offsets[-1] + len(segments[-1][1]))
    image[:64] = struct.pack("<16sHHIQQQIHHHHHH", b"\x7fELF\x02\x01\x01" + b"\0" * 9,
                             2, 183, 1, base, 64, 0, 0, 64, 56, 3, 0, 0, 0)
    for i, ((mem_off, data), file_off) in enumerate(zip(segments, offsets)):
        flags = [5, 4, 6][i]
        bss = struct.unpack_from("<I", raw, 0x3C)[0] if i == 2 else 0
        struct.pack_into("<IIQQQQQQ", image, 64 + i * 56, 1, flags, file_off,
                         base + mem_off, base + mem_off, len(data), len(data) + bss, 0x1000)
        image[file_off:file_off + len(data)] = data
    dest = ROOT / "build/ps5/diagnostic-main.elf"
    dest.write_bytes(image)
    print("ELF", dest, len(image))
    raise SystemExit
for off, data in segments[1:]:
    for match in re.finditer(rb"[ -~]{6,}", data):
        value = match.group().decode("ascii", "replace")
        if re.search(r"voice|language|vo_core|Wwise|PostEvent|AkSound|IRIS", value, re.I):
            print(hex(off + match.start()), repr(value[:150]))
