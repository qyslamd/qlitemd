#!/usr/bin/env python3
"""Unit tests for scripts/package_core_sdk.py."""

from __future__ import annotations

import hashlib
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))

import package_core_sdk as pkg  # noqa: E402


class PackageCoreSdkTest(unittest.TestCase):
    def make_stage(self, root: Path, platform: str) -> Path:
        stage = root / f"stage-{platform}"
        for rel in pkg.required_files(platform):
            path = stage / rel
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(f"fixture:{platform}:{rel}".encode())
        return stage

    def test_all_platforms_have_expected_runtime_libraries(self) -> None:
        for platform in pkg.PLATFORMS:
            files = pkg.required_files(platform)
            if platform.startswith("win-"):
                for rel in (
                    "bin/qlitemd_mdhtml_c.dll",
                    "bin/ratex_ffi.dll",
                    "bin/merman_ffi.dll",
                    "bin/resvg.dll",
                ):
                    self.assertIn(rel, files)
            else:
                for rel in (
                    "lib/libqlitemd_mdhtml_c.so",
                    "lib/libratex_ffi.so",
                    "lib/libmerman_ffi.so",
                    "lib/libresvg.so",
                ):
                    self.assertIn(rel, files)

    def test_package_sdk_writes_rooted_zip_and_digest(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for platform in pkg.PLATFORMS:
                stage = self.make_stage(root, platform)
                out = root / "dist"
                archive = pkg.package_sdk(stage, out, "1.2.3", platform)
                self.assertEqual(archive.name,
                                 f"qlitemd-1.2.3-core-sdk-{platform}.zip")
                self.assertTrue(archive.is_file())

                digest_file = out / f"{archive.name}.sha256"
                expected = hashlib.sha256(archive.read_bytes()).hexdigest()
                self.assertTrue(digest_file.read_text(encoding="ascii").startswith(
                    f"{expected}  {archive.name}"))

                root_name = f"qlitemd-1.2.3-core-sdk-{platform}"
                with zipfile.ZipFile(archive) as bundle:
                    names = set(bundle.namelist())
                    self.assertIn(f"{root_name}/CORE-SDK-INFO.txt", names)
                    for rel in pkg.required_files(platform):
                        self.assertIn(f"{root_name}/{rel}", names)
                    info = bundle.read(f"{root_name}/CORE-SDK-INFO.txt").decode()
                    self.assertIn("version: 1.2.3", info)
                    self.assertIn(f"platform: {platform}", info)

    def test_missing_required_file_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            stage = self.make_stage(root, "win-x64")
            (stage / "bin/resvg.dll").unlink()
            with self.assertRaises(pkg.PackagingError) as ctx:
                pkg.package_sdk(stage, root / "dist", "1.2.3", "win-x64")
            self.assertIn("bin/resvg.dll", str(ctx.exception))

    def test_unknown_platform_is_rejected(self) -> None:
        with self.assertRaises(pkg.PackagingError):
            pkg.required_files("macos-x64")

    def test_main_returns_nonzero_for_incomplete_stage(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            stage = root / "empty"
            stage.mkdir()
            code = pkg.main([
                "--version", "1.2.3",
                "--platform", "linux-arm64",
                "--stage", str(stage),
                "--out", str(root / "dist"),
            ])
            self.assertEqual(code, 1)
            self.assertFalse((root / "dist").exists())


if __name__ == "__main__":
    unittest.main()
