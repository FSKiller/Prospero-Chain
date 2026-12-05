"""Cross compile the portable ImGui menu and Vulkan backend for PS5."""

import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SDK = ROOT / "toolchain/ps5-sdk"
VULKAN = ROOT.parent / "ps5-plume-triangle-reference/thirdparty/plume/contrib/Vulkan-Headers/include"
VOLK = ROOT.parent / "ps5-plume-triangle-reference/thirdparty/plume/contrib/volk"
IMGUI = ROOT / "runtime/third_party/imgui"
OUT = ROOT / "build/ps5/menu"
SOURCES = (
    "runtime/ui/menu.cpp",
    "runtime/ui/option_rows.cpp",
    "runtime/ui/binds_page.cpp",
    "runtime/ui/cheats_tab.cpp",
    "runtime/third_party/imgui/imgui.cpp",
    "runtime/third_party/imgui/imgui_draw.cpp",
    "runtime/third_party/imgui/imgui_tables.cpp",
    "runtime/third_party/imgui/imgui_widgets.cpp",
    "runtime/third_party/imgui/backends/imgui_impl_vulkan.cpp",
)


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    # Clang 18 lacks C23 #embed. Generate the font bytes in ignored build output.
    font = (ROOT / "runtime/ui/fonts/Roboto-Medium.ttf").read_bytes()
    (OUT / "roboto_embed.inc").write_text(
        "".join("\n" + ",".join(str(x) for x in font[i:i + 24]) + ","
                for i in range(0, len(font), 24)) + "\n"
    )
    for name in SOURCES:
        source = ROOT / name
        obj = OUT / (source.stem + ".o")
        subprocess.run([
            "clang++-18", "-target", "x86_64-sie-ps5", "-isysroot", str(SDK),
            "-isystem", str(SDK / "target/include/c++/v1"),
            "-isystem", str(SDK / "target/include"), "-std=c++23", "-O1",
            "-fPIC", "-fno-stack-protector", "-femulated-tls",
            "-fdenormal-fp-math=ieee", "-Wall", "-Wextra", "-Werror",
            "-Wno-bitwise-instead-of-logical", "-Wno-unreachable-code-generic-assoc",
            "-Wno-missing-field-initializers",
            "-DIMGUI_IMPL_VULKAN_USE_VOLK",
            "-I", str(ROOT / "runtime"), "-I", str(IMGUI), "-I", str(VULKAN), "-I", str(VOLK), "-I", str(OUT),
            "-c", str(source), "-o", str(obj),
        ], check=True)
        print(obj)


if __name__ == "__main__":
    main()
