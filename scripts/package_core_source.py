#!/usr/bin/env python3
"""Package the Qt-free qlitemd core source tree (layer: core-src)."""

from __future__ import annotations

import argparse
import shutil
import tempfile
from pathlib import Path

import package_source_common as common


def stage_package(root: Path, stage: Path, version: str) -> None:
    if stage.exists():
        shutil.rmtree(stage)
    stage.mkdir(parents=True)
    for name in ("CMakeLists.txt", "LICENSE", "NOTICE", "README.md", "README.zh-CN.md"):
        common.copy_file(root / name, stage / name)
    common.copy_tree(root / "cmake", stage / "cmake")
    common.copy_tree(root / "src" / "mdhtml", stage / "src" / "mdhtml")
    common.copy_tree(root / "resources", stage / "resources")
    common.copy_tree(root / "tests" / "mdhtml", stage / "tests" / "mdhtml")
    common.copy_tree(root / "tests" / "sdk_consumer", stage / "tests" / "sdk_consumer")
    common.copy_tree(root / "tests" / "packaging", stage / "tests" / "packaging")
    common.copy_tree(root / "tests" / "support", stage / "tests" / "support")
    common.copy_tree(root / "3rdparty" / "quickjs-ng", stage / "3rdparty" / "quickjs-ng")
    common.copy_tree(root / "3rdparty" / "patches", stage / "3rdparty" / "patches")
    common.copy_file(
        root / "3rdparty" / "md4c-0.6.0.zip", stage / "3rdparty" / "md4c-0.6.0.zip"
    )
    for name in ("resvg", "ratex", "merman"):
        src = root / "3rdparty" / name
        dst = stage / "3rdparty" / name
        for sub in ("include", "bin"):
            if (src / sub).is_dir():
                common.copy_tree(src / sub, dst / sub)
        for license_name in ("LICENSE", "LICENSE-APACHE", "LICENSE-MIT",
                             "THIRD_PARTY_NOTICES.md", "VERSION.md"):
            license_file = src / license_name
            if license_file.is_file():
                common.copy_file(license_file, dst / license_name)
    common.copy_file(
        root / "scripts" / "package_core_sdk.py",
        stage / "scripts" / "package_core_sdk.py",
    )
    common.copy_file(
        root / "scripts" / "package_source_common.py",
        stage / "scripts" / "package_source_common.py",
    )
    info = f"""qlitemd core source package
===========================

version: {version}
commit: {common.git_commit(root)}

Build the core SDK with:
  cmake -S . -B build -G Ninja -DQLITEMD_CORE_ONLY=ON
  cmake --build build
  cmake --install build --prefix stage --component Development
  cmake --install build --prefix stage --component Licenses

This package contains the zero-Qt core, pinned third-party sources/native
backends and core tests. The Qt sub-package and applications are separate.
"""
    (stage / "PACKAGE-INFO.txt").write_text(info, encoding="utf-8")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", default=Path(__file__).resolve().parent.parent, type=Path)
    parser.add_argument("--out", default=Path("dist"), type=Path)
    parser.add_argument("--version", default="")
    args = parser.parse_args(argv)
    root = args.root.resolve()
    out = args.out.resolve()
    version = args.version or common.project_version(root)
    with tempfile.TemporaryDirectory() as tmp:
        stage = Path(tmp) / f"qlitemd-{version}-core-src"
        stage_package(root, stage, version)
        archive = common.write_tar_gz(
            stage, out / f"qlitemd-{version}-core-src.tar.gz",
            f"qlitemd-{version}-core-src",
        )
    print(f"wrote {archive}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
