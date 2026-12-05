"""Inspect the SDK's first initializer PLT binding in the private local NSO."""

import ctypes
import sys
import types
from pathlib import Path

lib = ctypes.CDLL("liblz4.so.1")
lib.LZ4_decompress_safe.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_int, ctypes.c_int]
lib.LZ4_decompress_safe.restype = ctypes.c_int


def decompress(data, uncompressed_size):
    source = ctypes.create_string_buffer(data)
    target = ctypes.create_string_buffer(uncompressed_size)
    n = lib.LZ4_decompress_safe(source, target, len(data), uncompressed_size)
    if n != uncompressed_size:
        raise ValueError(f"LZ4 decompression returned {n}, expected {uncompressed_size}")
    return target.raw


sys.modules["lz4"] = types.ModuleType("lz4")
sys.modules["lz4.block"] = types.SimpleNamespace(decompress=decompress)
sys.modules["lz4"].block = sys.modules["lz4.block"]
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from recomp.nso import Nso  # noqa: E402

root = Path(__file__).resolve().parents[1]
sdk = Nso(root / "build/extracted/v101/exefs/sdk")
base = 0x7267600000
for address in (0x72681A3FF8, 0x72681A7758, 0x72681A7760,
                0x72681A70E8, 0x72681A70F0, 0x72681A70F8):
    target = address - base
    print(f"SDK PLT GOT offset: {target:#x}")
    for off, kind, si, addend in sdk.relocs:
        if off == target:
            print(f"relocation kind={kind} symbol={si} addend={addend:#x}")
            print(f"symbol={sdk.syms[si]}")
            break
    else:
        print("no relocation for this GOT slot")
print(f"resolved guest target offset: {0x72678AD2E0 - base:#x}")
for i, entry in enumerate(sdk.syms):
    if entry[3] == 0x72678AD2E0 - base:
        print(f"defined symbol {i}: {entry}")
    if entry[3] == 0x7267922E80 - base:
        print(f"trace 2048 symbol {i}: {entry}")
    if entry[3] == 0x7267921600 - base:
        print(f"trace 2316 symbol {i}: {entry}")
