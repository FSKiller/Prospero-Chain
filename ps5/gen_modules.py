"""Generate private 1.0.1 module glue with paths inside a mounted PS5 title.

This writes into ignored build/ output. It does not package or publish game data.
"""

import argparse
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import build_game  # noqa: E402  The desktop build owns module-glue formatting.


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--version", default="v101")
    parser.add_argument("--title-root", default="/app0")
    parser.add_argument("--out", type=Path, default=ROOT / "build/ps5/runtime-game")
    args = parser.parse_args()

    if args.version not in build_game.DISPLAY_VERSIONS:
        parser.error(f"unsupported game version: {args.version}")
    title_root = args.title_root.rstrip("/")
    if not title_root.startswith("/") or not title_root:
        parser.error("--title-root must be an absolute PS5 path")
    generated = ROOT / "generated" / args.version
    layout = build_game.read_layout(generated)
    expected = ROOT / "tools/data" / f"expected-v{build_game.DISPLAY_VERSIONS[args.version]}.json"
    hashes = json.loads(expected.read_text(encoding="utf-8"))["exefs_sha256"]
    linked = [name for name, _, _ in layout]
    missing = [name for name in linked if name not in hashes]
    if missing:
        parser.error(f"missing expected ExeFS hashes for: {missing}")
    paths = {name: Path(f"{title_root}/{name}") for name in ("exefs", "romfs", "profile")}
    args.out.mkdir(parents=True, exist_ok=True)
    output = args.out / "modules.c"
    content = build_game.module_glue(layout, linked, hashes, paths, args.version) + "\n"
    if not output.is_file() or output.read_text(encoding="utf-8") != content:
        output.write_text(content, encoding="utf-8")
    print(f"Generated {output} for {len(linked)} modules under {title_root}")


if __name__ == "__main__":
    main()
