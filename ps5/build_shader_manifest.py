"""List translated PS5 shader variants for first-launch GPU preparation.

This lists only variants already present in shader-cache.pack. It does not
translate previously unseen game shader bindings.
"""

import argparse
import hashlib
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from pack_shader_cache import read_pack  # noqa: E402
from shader_census import inventory  # noqa: E402
from prepare_shader_cache import ANSWERS, host_id  # noqa: E402
from prepare_captured_shaders import code_hash, packed_answers, read_input  # noqa: E402


def sha(value):
    return hashlib.sha256(value).digest()


def main():
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("--cache", type=Path, default=ROOT / "build/ps5/default-shader-cache-ps5/shader-cache")
    p.add_argument("--misses", type=Path, default=ROOT.parent / "shader-misses")
    p.add_argument("--out", type=Path, required=True)
    a = p.parse_args()

    packed_path = a.cache / "shader-cache.pack"
    entries = read_pack(packed_path)
    if not entries:
        raise SystemExit(f"missing or invalid pack: {packed_path}")
    base = bytes.fromhex((ROOT / "build/xlate/ac_xlate.id").read_text().strip())
    identity = host_id(base, 1, 0, (64, 32, 32), 8)
    sources = inventory(ROOT / "build/extracted/v101/romfs")
    records = {}

    def add(stage, h, answers):
        use_name = sha(b"TKSU" + identity + h)
        ent = entries.get((3, use_name))
        if not ent or ent[1] != 20:
            return False
        with packed_path.open("rb") as f:
            f.seek(ent[0])
            data = f.read(20)
        magic, version, slots, attrs, fouts = struct.unpack("<5I", data)
        if (magic, version) != (0x4D554B54, 1):
            return False
        if answers is None:
            raw = bytearray(ANSWERS)
            for i in range(32):
                if not slots >> i & 1:
                    raw[i] = 0
            packed_answers_bytes = bytes(raw)
        else:
            packed_answers_bytes = packed_answers(answers, (slots, attrs, fouts))
        iid = sha(b"TKSI" + struct.pack("<I", 2) + h + packed_answers_bytes)
        key = sha(b"TKSK" + struct.pack("<I", 4) + identity + iid)
        if (1, key) not in entries or (2, key) not in entries:
            return False
        records[iid] = stage
        return True

    default_found = sum(add({"vs": 0, "ps": 4, "cs": 5}[s["stage"]], h, None)
                        for h, s in sources.items())
    capture_files = sorted(a.misses.glob("*.in"))
    captured_found = 0
    for path in capture_files:
        stage, answers, control, code, c1 = read_input(path)
        captured_found += add(stage, code_hash(stage, control, code, c1), answers)
    if default_found != len(sources) or captured_found != len(capture_files):
        raise SystemExit(f"manifest incomplete: defaults {default_found}/{len(sources)}, "
                         f"captures {captured_found}/{len(capture_files)}")

    a.out.parent.mkdir(parents=True, exist_ok=True)
    body = b"".join(bytes((stage, 1, 0, 0)) + iid for iid, stage in sorted(records.items()))
    data = struct.pack("<8sII", b"ACSPRP\0\0", 1, 36) + body
    tmp = a.out.with_suffix(a.out.suffix + ".tmp")
    tmp.write_bytes(data)
    tmp.replace(a.out)
    print(f"Prepared manifest: {len(records)} variants, {default_found} defaults, "
          f"{captured_found} captures, {len(data)} bytes: {a.out}")


if __name__ == "__main__":
    main()
