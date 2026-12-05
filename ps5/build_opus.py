"""Build pinned upstream Opus as a static PS5 library for hwopus."""

import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SDK = ROOT / "toolchain/ps5-sdk"
SRC = ROOT / "build/ps5/deps/opus-src"
OUT = ROOT / "build/ps5/deps/opus-build"
COMMIT = "ddbe48383984d56acd9e1ab6a090c54ca6b735a6"


def main() -> None:
    if not (SRC / "CMakeLists.txt").is_file():
        raise SystemExit("official Opus v1.5.2 source is missing under build/ps5/deps/opus-src")
    head = subprocess.check_output(["git", "-C", str(SRC), "rev-parse", "HEAD"], text=True).strip()
    if head != COMMIT:
        raise SystemExit(f"Expected Opus v1.5.2 commit {COMMIT}, got {head}")
    OUT.mkdir(parents=True, exist_ok=True)
    toolchain = OUT / "ps5-toolchain.cmake"
    toolchain.write_text(
        "set(CMAKE_SYSTEM_NAME Generic)\n"
        "set(CMAKE_SYSTEM_PROCESSOR x86_64)\n"
        "set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)\n"
        "set(CMAKE_C_COMPILER clang-18)\n"
        "set(CMAKE_C_COMPILER_TARGET x86_64-sie-ps5)\n"
        f"set(CMAKE_SYSROOT \"{SDK}\")\n"
        f"set(CMAKE_C_FLAGS_INIT \"-isystem {SDK / 'target/include'} -fPIC -fno-stack-protector -femulated-tls\")\n"
        f"set(CMAKE_AR \"{SDK / 'bin/llvm-ar'}\")\n"
        f"set(CMAKE_RANLIB \"{SDK / 'bin/llvm-ranlib'}\")\n"
    )
    subprocess.run([
        "cmake", "-S", str(SRC), "-B", str(OUT), "-G", "Ninja",
        f"-DCMAKE_TOOLCHAIN_FILE={toolchain}", "-DCMAKE_BUILD_TYPE=Release",
        "-DOPUS_BUILD_SHARED_LIBRARY=OFF", "-DOPUS_BUILD_TESTING=OFF",
        "-DOPUS_BUILD_PROGRAMS=OFF", "-DOPUS_DISABLE_INTRINSICS=ON",
    ], check=True)
    subprocess.run(["cmake", "--build", str(OUT), "--parallel", "4"], check=True)
    archive = OUT / "libopus.a"
    if not archive.is_file():
        raise SystemExit(f"Opus build did not produce {archive}")
    print(archive)


if __name__ == "__main__":
    main()
