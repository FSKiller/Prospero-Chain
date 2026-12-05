"""Check that the PS5 archive builder follows the lifter manifest safely."""

import importlib.util
import json
import tempfile
import unittest
from argparse import Namespace
from pathlib import Path


SCRIPT = Path(__file__).resolve().parents[1] / "ps5/build_gamecode.py"
SPEC = importlib.util.spec_from_file_location("ps5_gamecode", SCRIPT)
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


class SourceManifestTest(unittest.TestCase):
    def make_sources(self, generated):
        (generated / "layout.h").write_text("#define ROMFS_SIZE 0x0ull\n", encoding="utf-8")
        (generated / "patches.h").touch()
        module = generated / "main"
        module.mkdir()
        for name in ("main_0000.c", "main_table.c", "stale.c"):
            (module / name).touch()
        return module

    def test_sources_come_from_manifest(self):
        with tempfile.TemporaryDirectory() as directory:
            generated = Path(directory)
            module = self.make_sources(generated)
            (module / "manifest.json").write_text(json.dumps({
                "module": "main", "chunks": ["main_0000.c"], "table": "main_table.c"
            }), encoding="utf-8")
            self.assertEqual([path.name for path in MODULE.sources(generated)],
                             ["main_0000.c", "main_table.c"])

    def test_manifest_cannot_escape_generated_directory(self):
        with tempfile.TemporaryDirectory() as directory:
            generated = Path(directory)
            module = self.make_sources(generated)
            (module / "manifest.json").write_text(json.dumps({
                "module": "main", "chunks": ["../outside.c"], "table": "main_table.c"
            }), encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "unsafe"):
                MODULE.sources(generated)

    def test_incomplete_romfs_layout_cannot_build(self):
        with tempfile.TemporaryDirectory() as directory:
            generated = Path(directory)
            module = self.make_sources(generated)
            (module / "manifest.json").write_text(json.dumps({
                "module": "main", "chunks": ["main_0000.c"], "table": "main_table.c"
            }), encoding="utf-8")
            args = Namespace(generated=generated, sdk=None, out=generated / "out",
                             clang="clang-18", dry_run=False)
            with self.assertRaisesRegex(ValueError, "ROMFS_SIZE=0"):
                MODULE.build(args)


if __name__ == "__main__":
    unittest.main()
