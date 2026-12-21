#!/usr/bin/env python3
"""Unit tests for scripts/package_core_sdk.py."""

from __future__ import annotations

import hashlib
import sys
import tarfile
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))

import package_core_sdk as pkg  # noqa: E402


class PackageCoreSdkTest(unittest.TestCase):
    def make_stage(
        self, root: Path, platform: str, with_resvg: bool = False
    ) -> Path:
        stage = root / f"stage-{platform}"
        for rel in pkg.required_files(platform):
            path = stage / rel
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(f"fixture:{platform}:{rel}".encode())
        if with_resvg:
            for rel in pkg.optional_resvg_files(platform):
                path = stage / rel
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(f"resvg:{platform}:{rel}".encode())
        return stage

    def make_stages(
        self, root: Path, with_resvg: bool = False
    ) -> dict[str, Path]:
        return {
            platform: self.make_stage(root, platform, with_resvg)
            for platform in pkg.PLATFORMS
        }

    def test_required_and_forbidden_files_follow_the_abi_boundary(self) -> None:
        for platform in pkg.PLATFORMS:
            files = pkg.required_files(platform)
            if platform.startswith("win-"):
                for rel in (
                    "bin/qlitemd_mdhtml_c.dll",
                    "bin/ratex_ffi.dll",
                    "bin/merman_ffi.dll",
                    "lib/qlitemd_mdhtml_c.lib",
                    "include/qlitemd/mdhtml_c.h",
                ):
                    self.assertIn(rel, files)
                self.assertIn("lib/qlitemd_mdhtml.lib", pkg.forbidden_files(platform))
                self.assertIn("lib/md4c.lib", pkg.forbidden_files(platform))
                self.assertIn("lib/qjs.lib", pkg.forbidden_files(platform))
            else:
                for rel in (
                    "lib/libqlitemd_mdhtml_c.so",
                    "lib/libratex_ffi.so",
                    "lib/libmerman_ffi.so",
                    "include/qlitemd/mdhtml_c.h",
                ):
                    self.assertIn(rel, files)
                self.assertIn("lib/libqlitemd_mdhtml.a", pkg.forbidden_files(platform))

    def test_package_sdk_writes_single_multi_platform_tar_and_digest(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            stages = self.make_stages(root, with_resvg=True)
            out = root / "dist"
            archive = pkg.package_sdk(stages, out, "1.2.3")
            self.assertEqual(archive.name, "qlitemd-1.2.3-core-sdk.tar.gz")
            self.assertTrue(archive.is_file())

            digest_file = out / f"{archive.name}.sha256"
            expected = hashlib.sha256(archive.read_bytes()).hexdigest()
            self.assertTrue(
                digest_file.read_text(encoding="ascii").startswith(
                    f"{expected}  {archive.name}"
                )
            )

            root_name = "qlitemd-1.2.3-core-sdk"
            with tarfile.open(archive, "r:gz") as bundle:
                names = set(bundle.getnames())
                self.assertIn(f"{root_name}/CORE-SDK-INFO.txt", names)
                for platform in pkg.PLATFORMS:
                    for rel in pkg.required_files(platform):
                        self.assertIn(f"{root_name}/{platform}/{rel}", names)
                info = bundle.extractfile(
                    f"{root_name}/CORE-SDK-INFO.txt"
                ).read().decode()
                self.assertIn("version: 1.2.3", info)
                self.assertIn("win-x64", info)
                self.assertIn("linux-arm64", info)

    def test_resvg_is_optional(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            stages = self.make_stages(root, with_resvg=False)
            archive = pkg.package_sdk(stages, root / "dist", "1.2.3")
            self.assertTrue(archive.is_file())

    def test_partial_resvg_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            stages = self.make_stages(root, with_resvg=True)
            (stages["win-x64"] / "bin/resvg.dll").unlink()
            with self.assertRaises(pkg.PackagingError) as ctx:
                pkg.package_sdk(stages, root / "dist", "1.2.3")
            self.assertIn("bin/resvg.dll", str(ctx.exception))

    def test_missing_required_file_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            stages = self.make_stages(root)
            (stages["win-x64"] / "bin/qlitemd_mdhtml_c.dll").unlink()
            with self.assertRaises(pkg.PackagingError) as ctx:
                pkg.package_sdk(stages, root / "dist", "1.2.3")
            self.assertIn("bin/qlitemd_mdhtml_c.dll", str(ctx.exception))

    def test_forbidden_static_library_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            stages = self.make_stages(root)
            forbidden = stages["win-x64"] / "lib/qlitemd_mdhtml.lib"
            forbidden.write_bytes(b"static")
            with self.assertRaises(pkg.PackagingError) as ctx:
                pkg.package_sdk(stages, root / "dist", "1.2.3")
            self.assertIn("lib/qlitemd_mdhtml.lib", str(ctx.exception))

    def test_missing_platform_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            stages = self.make_stages(root)
            del stages["linux-arm64"]
            with self.assertRaises(pkg.PackagingError) as ctx:
                pkg.package_sdk(stages, root / "dist", "1.2.3")
            self.assertIn("linux-arm64", str(ctx.exception))

    def test_unknown_platform_is_rejected(self) -> None:
        with self.assertRaises(pkg.PackagingError):
            pkg.required_files("macos-x64")

    def test_main_returns_nonzero_for_incomplete_stage(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            empty = root / "empty"
            empty.mkdir()
            code = pkg.main(
                [
                    "--version",
                    "1.2.3",
                    "--stage",
                    f"linux-arm64={empty}",
                    "--out",
                    str(root / "dist"),
                ]
            )
            self.assertEqual(code, 1)
            self.assertFalse((root / "dist").exists())


if __name__ == "__main__":
    unittest.main()
