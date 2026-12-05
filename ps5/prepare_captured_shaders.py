"""Translate PS5 shader misses into the existing offline cache pack.

Copy /data/AstralChain/shader-misses/*.in from the console, then pass that
directory here. Only actual play variants are translated.
"""

import argparse
import json
import struct
from pathlib import Path

from prepare_shader_cache import host_id, locations, sha, slot_mask

ROOT = Path(__file__).resolve().parent.parent
CONTROL = 0x880
TEX = (None, "1d", "1darray", "buffer", "2d", "2darray", "2dms", "2dmsarray", "3d", "cube", "cubearray")
FMT = (None, "R8Unorm", "R8Snorm", "R8Uint", "R8Sint", "R16Float", "R16Unorm", "R16Snorm", "R16Uint",
       "R16Sint", "R32Float", "R32Uint", "R32Sint", "R8G8Unorm", "R8G8Snorm", "R8G8Uint", "R8G8Sint",
       "R16G16Float", "R16G16Unorm", "R16G16Snorm", "R16G16Uint", "R16G16Sint", "R32G32Float", "R32G32Uint",
       "R32G32Sint", "R8G8B8A8Unorm", "R8G8B8A8Snorm", "R8G8B8A8Uint", "R8G8B8A8Sint", "R16G16B16A16Float",
       "R16G16B16A16Unorm", "R16G16B16A16Snorm", "R16G16B16A16Uint", "R16G16B16A16Sint", "R32G32B32A32Float",
       "R32G32B32A32Uint", "R32G32B32A32Sint", "R10G10B10A2Unorm", "R10G10B10A2Uint", "R11G11B10Float")
STAGE = {0: "vs", 4: "ps", 5: "cs"}


def read_input(path):
    data = path.read_bytes()
    if len(data) < 24:
        raise ValueError(f"{path}: short header")
    magic, version, stage, length, c1_len, ans_size = struct.unpack_from("<6I", data)
    if magic != 0x49534B54 or version != 2 or stage not in STAGE or ans_size != 156:
        raise ValueError(f"{path}: unsupported input header")
    expected = 24 + ans_size + CONTROL + length + c1_len
    if len(data) != expected or length < (0 if stage == 5 else 0x31):
        raise ValueError(f"{path}: incomplete input")
    answers = data[24:24 + ans_size]
    control = data[24 + ans_size:24 + ans_size + CONTROL]
    code = data[24 + ans_size + CONTROL:24 + ans_size + CONTROL + length]
    c1 = data[-c1_len:] if c1_len else b""
    return stage, answers, control, code, c1


def code_hash(stage, control, code, c1):
    return sha(struct.pack("<I", stage) + control + struct.pack("<Q", len(code)) + code +
               struct.pack("<I", len(c1)) + c1)


def packed_answers(raw, mask):
    slots, attrs, fouts = mask
    a = bytearray(raw)
    for i in range(32):
        if not slots >> i & 1:
            a[i] = a[32 + i] = a[64 + i] = 0
        if not attrs >> i & 1:
            a[96 + i] = 0
    for i in range(8):
        if not fouts >> i & 1:
            a[128 + i] = 0
    a[148] = 0  # depth_minus_w is not used in mask_answers
    return bytes(a[:142] + a[144:148] + bytes([a[149] << 7, a[150]]) + a[152:156])


def job_for(path, stage, a, control, code, c1, work):
    key = path.stem
    source = work / "source-code"
    source.mkdir(parents=True, exist_ok=True)
    code_path = source / f"{key}.code"
    code_path.write_bytes(code[0 if stage == 5 else 0x30:])
    job = {"key": key, "stage": STAGE[stage], "code": str(code_path), "c1": c1.hex(), "debug": False,
           "tex": {}, "img": {}, "attr": {}, "fout": {}, "shared": struct.unpack_from("<I", a, 144)[0]}
    for i in range(32):
        if a[i] and a[i] < len(TEX):
            job["tex"][str(i)] = TEX[a[i]]
        if a[32 + i] and a[32 + i] < len(TEX):
            fmt = FMT[a[64 + i]] if a[64 + i] < len(FMT) and a[64 + i] else "R8G8B8A8Unorm"
            job["img"][str(i)] = {"type": TEX[a[32 + i]], "fmt": fmt}
        if a[96 + i]:
            job["attr"][str(i)] = "sint" if a[96 + i] == 1 else "uint" if a[96 + i] == 2 else "float"
    for i in range(8):
        if a[128 + i]:
            job["fout"][str(i)] = "sint" if a[128 + i] == 1 else "uint" if a[128 + i] == 2 else "float"
    local = struct.unpack_from("<3H", a, 136)
    if stage == 5:
        job["local"] = list(local if any(local) else struct.unpack_from("<3I", control, 0x748))
    if stage == 4 and control[0x718] & 1:
        job["early_fragment_tests"] = True
    if stage == 0 and a[149]:
        job["mvprev"] = True
    if a[150]:
        job["alpha_test"] = a[150]
        job["alpha_ref_bits"] = struct.unpack_from("<I", a, 152)[0]
    subgroup = {0: 64, 4: 32, 5: 32}[stage]
    if subgroup != 32:
        job["subgroup"] = subgroup
    job["gather_bias"] = 8
    return job


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("misses", type=Path, help="folder containing captured .in files")
    parser.add_argument("--cache", type=Path, default=ROOT / "build/ps5/default-shader-cache-ps5/shader-cache")
    parser.add_argument("--work", type=Path, default=ROOT / "build/ps5/captured-shader-translation")
    args = parser.parse_args()
    from sys import path as syspath
    syspath.insert(0, str(ROOT / "tools"))
    from shader_census import translate
    from pack_shader_cache import pack

    files = sorted(args.misses.glob("*.in"))
    if not files:
        raise SystemExit(f"no .in files in {args.misses}")
    base = bytes.fromhex((ROOT / "build/xlate/ac_xlate.id").read_text().strip())
    identity = host_id(base, 1, 0, (64, 32, 32), 8)
    args.work.mkdir(parents=True, exist_ok=True)
    records, jobs = {}, {}
    for path in files:
        stage, answers, control, code, c1 = read_input(path)
        records[path.stem] = (stage, answers, control, code, c1)
        jobs[path.stem] = {"job": job_for(path, stage, answers, control, code, c1, args.work)}
    translated, failed, bad = translate(jobs, args.work, validate=False)
    if failed or bad or translated != len(jobs):
        raise SystemExit(f"translation incomplete: {translated}/{len(jobs)}; failures={failed}; invalid={bad}")
    args.cache.mkdir(parents=True, exist_ok=True)
    for stem, (stage, answers, control, code, c1) in records.items():
        spv = (args.work / "spv" / f"{stem}.spv").read_bytes()
        reflection = json.loads((args.work / "spv" / f"{stem}.res.json").read_text())
        inm, outm = locations(spv)
        mask = (slot_mask(reflection.get("tex_queried", [])) | slot_mask(reflection.get("img_queried", [])),
                inm if stage == 0 else 0, outm & 0xff if stage == 4 else 0)
        h = code_hash(stage, control, code, c1)
        iid = sha(b"TKSI" + struct.pack("<I", 2) + h + packed_answers(answers, mask))
        key = sha(b"TKSK" + struct.pack("<I", 4) + identity + iid).hex()
        use_name = sha(b"TKSU" + identity + h).hex()
        (args.cache / f"{key}.spv").write_bytes(spv)
        (args.cache / f"{key}.res.json").write_text(json.dumps(reflection), encoding="utf-8")
        (args.cache / f"{use_name}.use").write_bytes(struct.pack("<5I", 0x4D554B54, 1, *mask))
        print(f"{stem}: stage {STAGE[stage]}, cache key {key}, input id {iid.hex()}")
    n, added, skipped, size = pack(args.cache)
    print(f"Cache pack: {n} files, {added} added, {skipped} skipped, {size} bytes")


if __name__ == "__main__":
    main()
