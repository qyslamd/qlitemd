#!/usr/bin/env python3
"""Unit tests for layered source-package scripts."""

from __future__ import annotations

import sys
import tarfile
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))

import package_core_source as core_src  # noqa: E402
import package_full_source as full_src  # noqa: E402
import package_qt_markdown_view_source as qt_src  # noqa: E402
import package_source_common as common  # noqa: E402


def touch(path: Path, text: str = "x") -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")


def make_common_root(root: Path) -> None:
    touch(root / "CMakeLists.txt", "project(qlitemd VERSION 1.2.3 LANGUAGES CXX)\n")
    for name in ("LICENSE", "NOTICE", "README.md", "README.zh-CN.md"):
        touch(root / name)
    touch(root / "cmake" / "test_helpers.cmake")
    touch(root / "cmake" / "extract_dependencies.cmake")
    touch(root / "cmake" / "patch_dependencies.cmake")
    touch(root / "src" / "mdhtml" / "md_types.h")
    touch(root / "resources" / "highlight.min.js")
    touch(root / "tests" / "mdhtml" / "CMakeLists.txt")
    touch(root / "tests" / "sdk_consumer" / "CMakeLists.txt")
    touch(root / "tests" / "packaging" / "package_core_sdk_test.py")
    touch(root / "tests" / "support" / "markdown_test_wait.h")
    touch(root / "3rdparty" / "quickjs-ng" / "LICENSE")
    touch(root / "3rdparty" / "patches" / "qlitehtml" / "0001.patch")
    for archive in ("md4c-0.6.0.zip", "litehtml-0.10.tar.gz",
                    "qlitehtml-180e3eb.tar.gz"):
        touch(root / "3rdparty" / archive)
    for name in ("resvg", "ratex", "merman"):
        touch(root / "3rdparty" / name / "include" / "a.h")
        touch(root / "3rdparty" / name / "bin" / "a.bin")
        touch(root / "3rdparty" / name / "LICENSE")
    touch(root / "scripts" / "package_core_sdk.py")
    touch(root / "scripts" / "package_source_common.py")
    touch(root / "src" / "qt_markdown_view" / "CMakeLists.txt")
    touch(root / "src" / "qt_markdown_view" / "resources" / "themes" / "light.css")
    touch(root / "tests" / "qt_markdown_view_consumer" / "CMakeLists.txt")
    touch(root / "3rdparty" / "googletest" / "CMakeLists.txt")
    touch(root / "apps" / "qt_md_viewer" / "main.cpp")


def tar_names(archive: Path) -> set[str]:
    with tarfile.open(archive, "r:gz") as bundle:
        return set(bundle.getnames())


class PackageSourcesTest(unittest.TestCase):
    def test_core_source_package_contains_core_and_excludes_qt(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp) / "repo"
            make_common_root(root)
            out = Path(tmp) / "dist"
            code = core_src.main([
                "--root", str(root), "--out", str(out), "--version", "1.2.3"
            ])
            self.assertEqual(code, 0)
            archive = out / "qlitemd-1.2.3-core-src.tar.gz"
            names = tar_names(archive)
            self.assertIn("qlitemd-1.2.3-core-src/src/mdhtml/md_types.h", names)
            self.assertIn("qlitemd-1.2.3-core-src/3rdparty/md4c-0.6.0.zip", names)
            self.assertNotIn("qlitemd-1.2.3-core-src/src/qt_markdown_view/CMakeLists.txt", names)
            self.assertTrue((out / f"{archive.name}.sha256").is_file())

    def test_qt_source_package_contains_subpackage_and_archives(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp) / "repo"
            make_common_root(root)
            out = Path(tmp) / "dist"
            code = qt_src.main([
                "--root", str(root), "--out", str(out), "--version", "1.2.3"
            ])
            self.assertEqual(code, 0)
            archive = out / "qlitemd-1.2.3-qt-markdown-view-src.tar.gz"
            names = tar_names(archive)
            self.assertIn(
                "qlitemd-1.2.3-qt-markdown-view-src/src/qt_markdown_view/CMakeLists.txt",
                names,
            )
            self.assertIn(
                "qlitemd-1.2.3-qt-markdown-view-src/3rdparty/litehtml-0.10.tar.gz",
                names,
            )
            self.assertNotIn(
                "qlitemd-1.2.3-qt-markdown-view-src/src/mdhtml/md_types.h", names
            )

    def test_full_source_package_excludes_build_and_temp(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp) / "repo"
            make_common_root(root)
            touch(root / "build" / "junk.txt")
            touch(root / "temp" / "junk.txt")
            touch(root / "demo" / "shell" / "main.cpp")
            out = Path(tmp) / "dist"
            code = full_src.main([
                "--root", str(root), "--out", str(out), "--version", "1.2.3"
            ])
            self.assertEqual(code, 0)
            archive = out / "qlitemd-1.2.3-full-src.tar.gz"
            names = tar_names(archive)
            self.assertIn("qlitemd-1.2.3-full-src/demo/shell/main.cpp", names)
            self.assertNotIn("qlitemd-1.2.3-full-src/build/junk.txt", names)
            self.assertNotIn("qlitemd-1.2.3-full-src/temp/junk.txt", names)

    def test_common_write_tar_gz_digest(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            stage = Path(tmp) / "stage"
            touch(stage / "a.txt", "hello")
            archive = common.write_tar_gz(
                stage, Path(tmp) / "out" / "x.tar.gz", "x"
            )
            self.assertTrue(archive.is_file())
            self.assertIn("x/a.txt", tar_names(archive))


if __name__ == "__main__":
    unittest.main()
