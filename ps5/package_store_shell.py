"""Package and audit the clean store title; never read the private title tree."""

from __future__ import annotations

import hashlib
import json
import sys
import zipfile
from pathlib import Path

NAMES = (
    "eboot.bin",
    "sce_sys/param.json",
    "sce_sys/icon0.png",
    "sce_module/libc.prx",
    "SETUP.txt",
    "LICENSES/GPL-3.0.txt",
    "LICENSES/THIRD_PARTY_NOTICES.md",
)


def main() -> None:
    title, output = map(Path, sys.argv[1:])
    if title.name != "PPSA99813":
        raise SystemExit("Unexpected title directory")
    meta = json.loads((title / "sce_sys/param.json").read_text(encoding="utf-8"))
    if meta["titleId"] != title.name or meta["contentVersion"] != "01.000.001":
        raise SystemExit("Store metadata mismatch")
    if set(p.relative_to(title).as_posix() for p in title.rglob("*") if p.is_file()) != set(NAMES):
        raise SystemExit("Unexpected title files; refusing to package")
    if (title / "eboot.bin").stat().st_size > 2_000_000:
        raise SystemExit("Setup eboot unexpectedly large; refusing to package")
    if (title / "sce_sys/icon0.png").read_bytes()[:8] != b"\x89PNG\r\n\x1a\n":
        raise SystemExit("Invalid icon")
    output.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(output, "w", zipfile.ZIP_DEFLATED) as archive:
        for name in NAMES:
            archive.write(title / name, f"{title.name}/{name}")
    with zipfile.ZipFile(output) as archive:
        if archive.testzip() is not None or set(archive.namelist()) != {f"{title.name}/{n}" for n in NAMES}:
            raise SystemExit("Archive verification failed")
    digest = hashlib.sha256(output.read_bytes()).hexdigest()
    print(f"{output}: {output.stat().st_size:,} bytes; SHA256 {digest}")


if __name__ == "__main__":
    main()
