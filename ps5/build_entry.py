"""Rebuild the PS5 title entry without desktop-only command-line probes."""

from pathlib import Path

from check_runtime import check

ROOT = Path(__file__).resolve().parent.parent


def main() -> None:
    record = check(
        ROOT / "runtime/main.c", "clang-18", ROOT / "toolchain/ps5-sdk",
        ROOT / "generated/v101", ROOT / "build/ps5/runtime-objects",
    )
    if not record["ok"]:
        raise SystemExit(record["diagnostic"])
    print(ROOT / "build/ps5/runtime-objects/runtime/main.o")


if __name__ == "__main__":
    main()
