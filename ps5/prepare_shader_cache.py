"""Build runtime-keyed default shader variants from the owner's verified RomFS.

This is an offline cache seed, not complete variant coverage. The host options
must match vk_caps on the PS5; the script deliberately requires them explicitly.
"""

import argparse
import hashlib
import json
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from shader_census import STAGE, inventory, translate  # noqa: E402

STAGES = {"vs": 0, "ps": 4, "cs": 5}
ANSWERS = bytes([4] * 32 + [0] * 120)  # default 2D texture bindings; 152 bytes


def sha(data):
    return hashlib.sha256(data).digest()


def locations(data):
    """Match reflect_spirv's Location/OpVariable mask for input and output."""
    words = struct.unpack(f"<{len(data) // 4}I", data)
    if len(data) % 4 or len(words) < 5 or words[0] != 0x07230203:
        raise ValueError("malformed SPIR-V")
    loc = {}
    in_mask = out_mask = 0
    i = 5
    while i < len(words):
        width, op = words[i] >> 16, words[i] & 0xffff
        if not width or i + width > len(words):
            raise ValueError("malformed SPIR-V instruction")
        a = words[i + 1:i + width]
        if op == 71 and width >= 4 and a[1] == 30:
            loc[a[0]] = a[2]
        elif op == 59 and width >= 4 and a[1] in loc and loc[a[1]] < 32:
            if a[2] == 1:
                in_mask |= 1 << loc[a[1]]
            elif a[2] == 3:
                out_mask |= 1 << loc[a[1]]
        i += width
    return in_mask, out_mask


def slot_mask(values):
    result = 0
    for value in values:
        slot = int(value)
        if 0 <= slot < 32:
            result |= 1 << slot
    return result


def host_id(base, float64, align, subgroups, gather):
    if float64 and not align and subgroups == (32, 32, 32) and not gather:
        return base
    suffix = f"TKHO f64={int(float64)} sbuf={align} sg={','.join(map(str, subgroups))}"
    if gather:
        suffix += f" gather={gather}"
    return sha(base + suffix.encode())


def cache_keys(code_hash, identity, mask):
    slots, attrs, fouts = mask
    answers = bytearray(ANSWERS)
    for i in range(32):
        if not (slots >> i & 1):
            answers[i] = 0
    # Other default answer fields are already zero.
    iid = sha(b"TKSI" + struct.pack("<I", 2) + code_hash + answers)
    key = sha(b"TKSK" + struct.pack("<I", 4) + identity + iid)
    use_name = sha(b"TKSU" + identity + code_hash)
    return key.hex(), use_name.hex()


def main():
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("--version", default="v101")
    p.add_argument("--out", type=Path, default=ROOT / "build/ps5/default-shader-cache")
    p.add_argument("--float64", type=int, choices=(0, 1), required=True)
    p.add_argument("--sbuf-align", type=int, required=True)
    p.add_argument("--subgroups", type=int, nargs=3, required=True, metavar=("VS", "FS", "CS"))
    p.add_argument("--gather-bits", type=int, required=True)
    p.add_argument("--limit", type=int, help="compile only this many shaders for development")
    a = p.parse_args()
    out = a.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    base = bytes.fromhex((ROOT / "build/xlate/ac_xlate.id").read_text().strip())
    identity = host_id(base, a.float64, a.sbuf_align, tuple(a.subgroups), a.gather_bits)
    shaders = inventory(ROOT / "build/extracted" / a.version / "romfs")
    if a.limit is not None:
        shaders = dict(list(sorted(shaders.items()))[:a.limit])
    code_dir = out / "source-code"
    code_dir.mkdir(exist_ok=True)
    jobs = {}
    for h, s in shaders.items():
        stage = s["stage"]
        assert STAGES[stage] == STAGE[{"vs": b"VSO\x00", "ps": b"PSO\x00", "cs": b"CSO\x00"}[stage]]
        path = code_dir / f"{h.hex()}.code"
        path.write_bytes(s["code"][0 if stage == "cs" else 0x30:s["length"]])
        job = {"key": h.hex(), "stage": stage, "code": str(path), "c1": s["c1"].hex(),
               "debug": False, "tex": {str(i): "2d" for i in range(32)}, "img": {},
               "attr": {}, "fout": {}, "shared": 0}
        if stage == "cs":
            job["local"] = list(struct.unpack_from("<III", s["control"], 0x748))
        if stage == "ps" and s["control"][0x718] & 1:
            job["early_fragment_tests"] = True
        if not a.float64:
            job["softfloat64"] = True
        if a.sbuf_align:
            job["sbuf_align"] = a.sbuf_align
        subgroup = a.subgroups[{"vs": 0, "ps": 1, "cs": 2}[stage]]
        if subgroup != 32:
            job["subgroup"] = subgroup
        if a.gather_bits:
            job["gather_bias"] = a.gather_bits
        jobs[h.hex()] = {"job": job}
    translated, failed, bad = translate(jobs, out, validate=False)
    if failed or bad or translated != len(jobs):
        raise SystemExit(f"translation incomplete: {translated}/{len(jobs)}, failed={failed}, bad={bad}")
    cache = out / "shader-cache"
    cache.mkdir(exist_ok=True)
    for h in shaders:
        source = out / "spv" / h.hex()
        spv = (source.with_suffix(".spv")).read_bytes()
        reflection = json.loads((out / "spv" / f"{h.hex()}.res.json").read_text())
        inm, outm = locations(spv)
        mask = (slot_mask(reflection.get("tex_queried", [])) | slot_mask(reflection.get("img_queried", [])),
                inm if shaders[h]["stage"] == "vs" else 0,
                outm & 0xff if shaders[h]["stage"] == "ps" else 0)
        key, use_name = cache_keys(h, identity, mask)
        (cache / f"{key}.spv").write_bytes(spv)
        (cache / f"{key}.res.json").write_text(json.dumps(reflection), encoding="utf-8")
        (cache / f"{use_name}.use").write_bytes(struct.pack("<5I", 0x4d554b54, 1, *mask))
    (out / "ac_xlate.id").write_text(base.hex() + "\n")
    print(f"Prepared {len(shaders)} default runtime-keyed variants in {cache}")
    print(f"Host identity: {identity.hex()}; place ac_xlate.id beside the PS5 title and cache under shader-cache")
    print("Other binding variants remain unverified.")


if __name__ == "__main__":
    main()
