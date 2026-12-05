"""Stage a private PS5 title using the freshly built guest eboot and owned game data."""

import argparse
import hashlib
import json
import os
import re
import shutil
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
REFERENCE = ROOT.parent / "ps5-plume-triangle-reference"
TITLE = ROOT / "build/ps5/release/PPSA99813"


def copy(source: Path, target: Path) -> None:
    if not source.is_file():
        raise SystemExit(f"missing title input: {source}")
    target.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source, target)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--icon", type=Path, help="optional owner-supplied 512x512 PNG icon")
    parser.add_argument("--out", type=Path, default=TITLE)
    args = parser.parse_args()
    title = args.out.resolve()
    meta = ROOT / "ps5/romfs_param.json"
    assert json.loads(meta.read_text(encoding="utf-8"))["titleId"] == "PPSA99813"
    copy(ROOT / "build/ps5/guest-entry-update/PPSA99813/eboot.bin", title / "eboot.bin")
    copy(meta, title / "sce_sys/param.json")
    copy(args.icon or REFERENCE / "sce_sys/icon0.png", title / "sce_sys/icon0.png")
    copy(REFERENCE / "runtime/libc.prx", title / "sce_module/libc.prx")
    expected = json.loads((ROOT / "tools/data/expected-v1.0.1.json").read_text(encoding="utf-8"))["exefs_sha256"]
    for name in ("main", "main.npdm", "rtld", "sdk"):
        source = ROOT / "build/extracted/v101/exefs" / name
        if hashlib.sha256(source.read_bytes()).hexdigest() != expected[name]:
            raise SystemExit(f"ExeFS hash mismatch: {name}")
        copy(source, title / "exefs" / name)
    copy(ROOT / "build/ps5/runtime-game/romfs-index.bin", title / "romfs-index.bin")
    image = ROOT / "build/extracted/v101/romfs/romfs.bin"
    config = (ROOT / "build/ps5/runtime-game/romfs_config.h").read_text(encoding="utf-8")
    size = int(re.search(r"#define ROMFS_IMAGE_SIZE (\d+)ull", config).group(1))
    index_hash = re.search(r'#define ROMFS_INDEX_SHA256 "([0-9a-f]{64})"', config).group(1)
    if image.stat().st_size != size:
        raise SystemExit("RomFS size differs from the generated index")
    if hashlib.sha256((title / "romfs-index.bin").read_bytes()).hexdigest() != index_hash:
        raise SystemExit("RomFS index hash mismatch")
    target = title / "romfs/romfs.bin"
    target.parent.mkdir(parents=True, exist_ok=True)
    if not target.exists():
        try:
            os.link(image, target)
        except OSError:
            shutil.copyfile(image, target)
    elif not os.path.samefile(image, target):
        if target.stat().st_size != image.stat().st_size:
            raise SystemExit(f"existing RomFS differs: {target}")
        with image.open("rb") as source, target.open("rb") as staged:
            while True:
                a, b = source.read(1024 * 1024), staged.read(1024 * 1024)
                if a != b:
                    raise SystemExit(f"existing RomFS differs: {target}")
                if not a:
                    break
    print(f"Private PS5 title staged at {title}")
    print("Do not commit or distribute this folder: it contains game files.")


if __name__ == "__main__":
    main()
