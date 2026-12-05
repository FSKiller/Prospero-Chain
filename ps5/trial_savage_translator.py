"""Sample Astral Chain shaders against Savage Wind's native Maxwell translator."""

import argparse
import json
import random
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "build/ps5/savage-translator-trial"


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--per-stage", type=int, default=8)
    p.add_argument("--skip-glsl", action="store_true", help="measure translation coverage without GLSL compilation")
    p.add_argument("--translator", type=Path, default=ROOT.parent / "savagewind-ps5-reference")
    p.add_argument("--cc", default="clang-18")
    p.add_argument("--glslang", default="glslangValidator")
    a = p.parse_args()
    OUT.mkdir(parents=True, exist_ok=True)
    source = a.translator / "runtime/nvn/maxwell/translate.c"
    binary = OUT / "trial"
    subprocess.run([a.cc, "-O1", "-std=gnu11", str(ROOT / "ps5/savage_translator_trial.c"),
                    str(source), "-lm", "-o", str(binary)], check=True)
    jobs = json.loads((ROOT / "build/v101/shaders/jobs.json").read_text())
    rng = random.Random(0xA57A1C)
    rows = []
    for stage in ("vs", "ps", "cs"):
        keys = [key for key, row in jobs.items() if row["job"]["stage"] == stage]
        for key in rng.sample(keys, min(a.per_stage, len(keys))):
            code = (ROOT / "build/v101/shaders/code" / f"{key}.code").read_bytes()
            if stage != "cs":
                code = bytes(0x30) + code
            input_path = OUT / f"{key}.bin"
            glsl_path = OUT / f"{key}.{ {'vs':'vert','ps':'frag','cs':'comp'}[stage] }"
            input_path.write_bytes(code)
            run = subprocess.run([str(binary), stage, str(input_path), str(glsl_path)],
                                 text=True, capture_output=True)
            validation = None
            if run.returncode == 0 and not a.skip_glsl:
                validation = subprocess.run([a.glslang, "-V", "--target-env", "vulkan1.3",
                                             str(glsl_path), "-o", str(glsl_path) + ".spv"],
                                            text=True, capture_output=True)
            rows.append({"key": key, "stage": stage, "translated": run.returncode == 0,
                         "glsl_compiled": validation is not None and validation.returncode == 0,
                         "error": (run.stderr if run.returncode else
                                   validation.stdout + validation.stderr if validation and validation.returncode else "")[:800]})
    report = {"translator": str(source), "sample_per_stage": a.per_stage,
              "glsl_validation_skipped": a.skip_glsl,
              "counts": {f"{stage}:translated": sum(r["stage"] == stage and r["translated"] for r in rows)
                         for stage in ("vs", "ps", "cs")},
              "results": rows}
    (OUT / "result.json").write_text(json.dumps(report, indent=2) + "\n")
    print(f"{len(rows)} shaders: {sum(r['translated'] for r in rows)} translated, "
          f"{sum(r['glsl_compiled'] for r in rows)} GLSL compiled; {OUT / 'result.json'}")


if __name__ == "__main__":
    main()
