"""Tests for the cross-platform CUDA release CLI (tools/release_cuda.py)."""
from __future__ import annotations

import importlib.util
import subprocess
import sys
import tarfile
import tempfile
import unittest
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "tools/release_cuda.py"


def load_module():
    spec = importlib.util.spec_from_file_location("release_cuda", SCRIPT)
    assert spec and spec.loader
    mod = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = mod
    spec.loader.exec_module(mod)
    return mod


class ReleaseCudaTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.mod = load_module()

    def _make_vst3(self, base: Path, binary_rel: str) -> Path:
        vst = base / "BoratoNT1_artefacts/Release/VST3/Borato NT-1.vst3"
        (vst / binary_rel).parent.mkdir(parents=True, exist_ok=True)
        (vst / binary_rel).write_bytes(b"binary")
        (vst / "Contents/Resources").mkdir(parents=True, exist_ok=True)
        (vst / "Contents/Resources/moduleinfo.json").write_text('{"Version": "0.2.0"}')
        return vst

    def test_rejects_standalone_leak(self):
        with tempfile.TemporaryDirectory() as tmp:
            rel = Path(tmp)
            self._make_vst3(rel, "Contents/x86_64-linux/Borato NT-1.so")
            (rel / "BoratoNT1_artefacts/Release/Standalone").mkdir(parents=True)
            with self.assertRaises(SystemExit) as ctx:
                self.mod.find_vst3(rel)
            self.assertIn("Standalone", str(ctx.exception))

    def test_rejects_missing_vst3_binary_or_metadata(self):
        with tempfile.TemporaryDirectory() as tmp:
            vst = Path(tmp) / "Borato NT-1.vst3"
            (vst / "Contents/Resources").mkdir(parents=True)
            (vst / "Contents/Resources/moduleinfo.json").write_text("{}")
            with self.assertRaises(SystemExit):
                self.mod.verify_vst3(vst, "Contents/x86_64-linux/Borato NT-1.so")

    def test_stages_and_packs_linux_tar_gz_and_windows_zip(self):
        with tempfile.TemporaryDirectory() as tmp:
            base = Path(tmp)
            vst = self._make_vst3(base / "rel", "Contents/x86_64-linux/Borato NT-1.so")
            self.mod.verify_vst3(vst, "Contents/x86_64-linux/Borato NT-1.so")
            pkg = base / "pkg"
            self.mod.stage_package(vst, pkg)

            tar_path = base / "out.tar.gz"
            self.mod.pack_tar_gz(pkg, tar_path)
            with tarfile.open(tar_path, "r:gz") as tf:
                names = set(tf.getnames())
            for doc in ("LICENSE", "THIRD_PARTY_NOTICES", "README.md", "presets.md"):
                self.assertIn(doc, names)
            self.assertIn("Borato NT-1.vst3/Contents/x86_64-linux/Borato NT-1.so", names)

            zip_path = base / "out.zip"
            self.mod.pack_zip(pkg, zip_path)
            with zipfile.ZipFile(zip_path, "r") as zf:
                znames = set(zf.namelist())
            self.assertIn("Borato NT-1.vst3/Contents/Resources/moduleinfo.json", znames)
            self.assertEqual(len(self.mod.sha256_file(zip_path)), 64)

    def test_cli_upload_requires_tag(self):
        proc = subprocess.run(
            [sys.executable, str(SCRIPT), "--upload", "--check-only"],
            cwd=ROOT,
            text=True,
            capture_output=True,
        )
        self.assertNotEqual(proc.returncode, 0)
        self.assertIn("--tag", proc.stderr)


if __name__ == "__main__":
    unittest.main()
