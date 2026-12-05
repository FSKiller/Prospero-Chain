"""Attempt an offline Astral Chain PS5 link and save linker diagnostics.

This does not sign or package the output. A successful link alone is not a
playable title; missing runtime adapters and console tests still matter.
"""

import argparse
import json
import re
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
WORKSPACE = ROOT.parent
SDK = ROOT / "toolchain/ps5-sdk"
BUILTINS = WORKSPACE / "ps5-plume-triangle-reference/vendor/ps5/sdk/libclang_rt.builtins-x86_64.a"
RADV = WORKSPACE / "ps5-plume-triangle-reference/.deps/native/radv-release/lib/libvulkan_radeon.ps5.a"
ZSTD = ROOT / "build/ps5/deps/zstd-src/lib/libzstd.a"
OPUS = ROOT / "build/ps5/deps/opus-build/libopus.a"
OUT = ROOT / "build/ps5/full-link"


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--main-object", type=Path, help="replace runtime/main.o for a staged build")
    parser.add_argument("--memory-object", type=Path, help="replace runtime/memory.o for a staged build")
    parser.add_argument("--loader-object", type=Path, help="replace runtime/loader.o for a staged build")
    parser.add_argument("--boot-object", type=Path, help="replace runtime/boot.o for a staged build")
    parser.add_argument("--romfs-object", type=Path, help="replace runtime-game/romfs.o for a staged build")
    parser.add_argument("--hostfn-object", type=Path, help="replace runtime/hostfn.o for a staged build")
    parser.add_argument("--ov-system-object", type=Path, help="replace runtime/ov_system.o for a staged build")
    parser.add_argument("--frame-rate-object", type=Path, help="replace runtime/frame_rate.o for a staged build")
    parser.add_argument("--audren-object", type=Path, help="replace runtime/audren.o for a staged build")
    parser.add_argument("--audout-object", type=Path, help="replace runtime/ov_audout.o for a staged build")
    parser.add_argument("--kernel-object", type=Path, help="replace runtime/kernel.o for a staged build")
    parser.add_argument("--dispatch-object", type=Path, help="replace runtime/dispatch.o for a staged build")
    parser.add_argument("--gfx-shader-object", type=Path, help="replace runtime/gfx_shader.o for a staged build")
    parser.add_argument("--vk-pipeline-object", type=Path, help="replace runtime/vk_pipeline.o for a staged build")
    parser.add_argument("--vk-device-object", type=Path, help="replace runtime/vk_device.o for a staged build")
    parser.add_argument("--vk-texture-object", type=Path, help="replace runtime/vk_texture.o for a staged build")
    parser.add_argument("--vk-exec-object", type=Path, help="replace runtime/vk_exec.o for a staged build")
    parser.add_argument("--vk-exec-draw-object", type=Path, help="replace runtime/vk_exec_draw.o for a staged build")
    parser.add_argument("--vk-lowlat-object", type=Path, help="add runtime/vk_lowlat.o for a staged build")
    parser.add_argument("--gfx-present-object", type=Path, help="replace runtime/gfx_present.o for a staged build")
    parser.add_argument("--swkbd-sdl-object", type=Path, help="replace runtime/swkbd_sdl.o for a staged build")
    parser.add_argument("--swkbd-object", type=Path, help="replace runtime/swkbd.o for a staged build")
    parser.add_argument("--ui-text-object", type=Path, help="replace runtime/ui_text.o for a staged build")
    parser.add_argument("--fsr3-object", type=Path, help="replace the PS5 FSR 3 stub with the real Vulkan host")
    parser.add_argument("--vk-dlaa-object", type=Path, help="replace runtime/vk_dlaa.o for a staged build")
    parser.add_argument("--vk-backend-object", type=Path, help="replace runtime/vk_backend.o for a staged build")
    parser.add_argument("--cfg-object", type=Path, help="replace runtime/cfg.o for a staged build")
    parser.add_argument("--runtime-objects", type=Path, help="replace the compiled runtime object set")
    parser.add_argument("--gamecode-archive", type=Path, help="replace the lifted game-code archive")
    parser.add_argument("--platform-archive", type=Path, help="replace the PS5 platform archive for a staged build")
    parser.add_argument("--out", type=Path, default=OUT)
    a = parser.parse_args()
    out = a.out.resolve()
    audit = json.loads((ROOT / "build/ps5/link-audit.json").read_text())
    # The real game-data build of patches.o supersedes the generic compile.
    inputs = [ROOT / name for name in audit["inputs"]
              if name != "build/ps5/runtime-objects/runtime/patches.o"]
    if a.platform_archive:
        original = ROOT / "build/ps5/platform/libastralchain_platform.a"
        if original not in inputs:
            raise SystemExit(f"platform archive absent from link audit: {original}")
        inputs = [a.platform_archive.resolve() if p == original else p for p in inputs]
    if a.main_object:
        original = ROOT / "build/ps5/runtime-objects/runtime/main.o"
        if original not in inputs:
            raise SystemExit(f"main object absent from link audit: {original}")
        inputs = [a.main_object.resolve() if p == original else p for p in inputs]
    if a.memory_object:
        original = ROOT / "build/ps5/runtime-objects/runtime/memory.o"
        if original not in inputs:
            raise SystemExit(f"memory object absent from link audit: {original}")
        inputs = [a.memory_object.resolve() if p == original else p for p in inputs]
    if a.loader_object:
        original = ROOT / "build/ps5/runtime-objects/runtime/loader.o"
        if original not in inputs:
            raise SystemExit(f"loader object absent from link audit: {original}")
        inputs = [a.loader_object.resolve() if p == original else p for p in inputs]
    if a.boot_object:
        original = ROOT / "build/ps5/runtime-objects/runtime/boot.o"
        if original not in inputs:
            raise SystemExit(f"boot object absent from link audit: {original}")
        inputs = [a.boot_object.resolve() if p == original else p for p in inputs]
    if a.romfs_object:
        original = ROOT / "build/ps5/runtime-game/romfs.o"
        if original not in inputs:
            raise SystemExit(f"romfs object absent from link audit: {original}")
        inputs = [a.romfs_object.resolve() if p == original else p for p in inputs]
    if a.hostfn_object:
        original = ROOT / "build/ps5/runtime-objects/runtime/hostfn.o"
        if original not in inputs:
            raise SystemExit(f"hostfn object absent from link audit: {original}")
        inputs = [a.hostfn_object.resolve() if p == original else p for p in inputs]
    if a.ov_system_object:
        original = ROOT / "build/ps5/runtime-objects/runtime/ov_system.o"
        if original not in inputs:
            raise SystemExit(f"ov_system object absent from link audit: {original}")
        inputs = [a.ov_system_object.resolve() if p == original else p for p in inputs]
    if a.frame_rate_object:
        original = ROOT / "build/ps5/runtime-objects/runtime/frame_rate.o"
        if original not in inputs:
            raise SystemExit(f"frame_rate object absent from link audit: {original}")
        inputs = [a.frame_rate_object.resolve() if p == original else p for p in inputs]
    if a.audren_object:
        original = ROOT / "build/ps5/runtime-objects/runtime/audren.o"
        if original not in inputs:
            raise SystemExit(f"audren object absent from link audit: {original}")
        inputs = [a.audren_object.resolve() if p == original else p for p in inputs]
    if a.kernel_object:
        original = ROOT / "build/ps5/runtime-objects/runtime/kernel.o"
        if original not in inputs:
            raise SystemExit(f"kernel object absent from link audit: {original}")
        inputs = [a.kernel_object.resolve() if p == original else p for p in inputs]
    if a.dispatch_object:
        original = ROOT / "build/ps5/runtime-objects/runtime/dispatch.o"
        if original not in inputs:
            raise SystemExit(f"dispatch object absent from link audit: {original}")
        inputs = [a.dispatch_object.resolve() if p == original else p for p in inputs]
    for source, replacement in (("gfx_shader", a.gfx_shader_object),
                                ("vk_pipeline", a.vk_pipeline_object),
                                ("vk_device", a.vk_device_object),
                                ("vk_texture", a.vk_texture_object),
                                ("vk_exec", a.vk_exec_object),
                                ("vk_exec_draw", a.vk_exec_draw_object),
                                ("gfx_present", a.gfx_present_object)):
        if replacement:
            original = ROOT / f"build/ps5/runtime-objects/runtime/{source}.o"
            if original not in inputs:
                raise SystemExit(f"{source} object absent from link audit: {original}")
            inputs = [replacement.resolve() if p == original else p for p in inputs]
    if a.runtime_objects:
        original = ROOT / "build/ps5/runtime-objects"
        inputs = [a.runtime_objects.resolve() / p.relative_to(original) if p.is_relative_to(original) else p
                  for p in inputs]
    for source, replacement in (("vk_dlaa", a.vk_dlaa_object), ("vk_backend", a.vk_backend_object),
                                ("cfg", a.cfg_object)):
        if replacement:
            original = (a.runtime_objects.resolve() if a.runtime_objects else ROOT / "build/ps5/runtime-objects") / f"runtime/{source}.o"
            if original not in inputs:
                raise SystemExit(f"{source} object absent from link audit: {original}")
            inputs = [replacement.resolve() if p == original else p for p in inputs]
    if a.swkbd_sdl_object:
        original = (a.runtime_objects.resolve() if a.runtime_objects else ROOT / "build/ps5/runtime-objects") / "runtime/swkbd_sdl.o"
        if original not in inputs:
            raise SystemExit(f"software keyboard object absent from link audit: {original}")
        inputs = [a.swkbd_sdl_object.resolve() if p == original else p for p in inputs]
    if a.swkbd_object:
        original = (a.runtime_objects.resolve() if a.runtime_objects else ROOT / "build/ps5/runtime-objects") / "runtime/swkbd.o"
        if original not in inputs:
            raise SystemExit(f"software keyboard guest object absent from link audit: {original}")
        inputs = [a.swkbd_object.resolve() if p == original else p for p in inputs]
    if a.ui_text_object:
        original = (a.runtime_objects.resolve() if a.runtime_objects else ROOT / "build/ps5/runtime-objects") / "runtime/ui_text.o"
        if original not in inputs:
            raise SystemExit(f"UI text object absent from link audit: {original}")
        inputs = [a.ui_text_object.resolve() if p == original else p for p in inputs]
    if a.gamecode_archive:
        original = ROOT / "build/ps5/gamecode/libastralchain_gamecode.a"
        if original not in inputs:
            raise SystemExit(f"game-code archive absent from link audit: {original}")
        inputs = [a.gamecode_archive.resolve() if p == original else p for p in inputs]
    inputs += [ROOT / "build/ps5/runtime-game/camera_speed.o",
               ROOT / "build/ps5/runtime-game/resolution.o",
               ROOT / "build/ps5/input/input_ps5.o",
               ROOT / "build/ps5/audio/ps5_audio.o",
               ROOT / "build/ps5/audio/audio_mixer.o",
               ROOT / "build/ps5/audio/ov_audout.o",
               ROOT / "build/ps5/audio/ov_hwopus.o"]
    if a.audout_object:
        original = ROOT / "build/ps5/audio/ov_audout.o"
        if original not in inputs:
            raise SystemExit(f"audout object absent from link audit: {original}")
        inputs = [a.audout_object.resolve() if p == original else p for p in inputs]
    inputs += [a.fsr3_object.resolve() if a.fsr3_object else ROOT / "build/ps5/runtime-objects/runtime/vk_fsr3_ps5.o"]
    if a.vk_lowlat_object:
        inputs.append(a.vk_lowlat_object.resolve())
    inputs += [ROOT / "build/ps5/menu" / (name + ".o") for name in (
        "menu", "option_rows", "binds_page", "cheats_tab",
        "imgui", "imgui_draw", "imgui_tables", "imgui_widgets", "imgui_impl_vulkan")]
    extra = [
        ROOT / "build/ps5/crt.o",
        ROOT / "build/ps5/runtime-objects/volk.o",
        ROOT / "build/ps5/runtime-objects/runtime/vk_vma.o",
        ZSTD, OPUS,
    ]
    paths = [*inputs, *extra, BUILTINS, RADV,
             SDK / "target/lib/libps5platform.a"]
    missing = [str(p) for p in paths if not p.is_file()]
    if missing:
        raise SystemExit(f"missing link inputs: {missing}")
    out.mkdir(parents=True, exist_ok=True)
    recipe = subprocess.check_output(["bash", str(ROOT / "ps5/radv_link_args.sh")])
    args = [part.decode() for part in recipe.split(b"\0") if part]
    divider = args.index("__RADV_INPUTS__")
    radv_flags, radv_inputs = args[:divider], args[divider + 1:]
    command = [
        str(SDK / "bin/prospero-lld"), "-T", str(ROOT / "ps5/astral-pie.ld"),
        "-e", "_start", "--error-limit=200",
        "--exclude-libs=ALL", "--version-script", str(ROOT / "ps5/no-exports.map"),
        *radv_flags,
        "-o", str(out / "astralchain.elf"), str(extra[0]),
        *(str(p) for p in inputs),
        *(str(p) for p in extra[1:]), *radv_inputs,
        "--as-needed",
        *(str(p) for p in sorted((SDK / "target/lib").glob("*.so"))),
    ]
    result = subprocess.run(command, text=True, capture_output=True)
    diagnostics = result.stdout + result.stderr
    (out / "link-attempt.txt").write_text(diagnostics)
    names = sorted(set(re.findall(r"^ld\.lld: error: undefined symbol: (.+)$",
                                  diagnostics, re.MULTILINE)))
    report = {
        "exit_code": result.returncode,
        "input_count": len(paths),
        "undefined_symbols_reported": names,
        "diagnostics_truncated_at_200_errors": "too many errors emitted" in diagnostics,
        "diagnostics_file": str(out / "link-attempt.txt"),
        "note": "Offline link attempt; no title was signed or run.",
    }
    (out / "link-result.json").write_text(json.dumps(report, indent=2) + "\n")
    print(f"Link exit={result.returncode}; {len(names)} distinct undefined names in diagnostics")
    print(f"First gaps: {', '.join(names[:25])}")
    print(f"Details: {out / 'link-attempt.txt'}")


if __name__ == "__main__":
    main()
