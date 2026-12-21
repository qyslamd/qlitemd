#!/usr/bin/env python3
"""Package the standalone qlitemd QtMarkdownView sub-package source tree."""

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
    for name in ("LICENSE", "NOTICE", "README.md", "README.zh-CN.md"):
        common.copy_file(root / name, stage / name)
    common.copy_tree(root / "cmake", stage / "cmake")
    common.copy_tree(root / "src" / "qt_markdown_view", stage / "src" / "qt_markdown_view")
    common.copy_tree(
        root / "tests" / "qt_markdown_view_consumer",
        stage / "tests" / "qt_markdown_view_consumer",
    )
    common.copy_tree(root / "3rdparty" / "patches", stage / "3rdparty" / "patches")
    common.copy_tree(root / "3rdparty" / "googletest", stage / "3rdparty" / "googletest")
    for archive in ("litehtml-0.10.tar.gz", "qlitehtml-180e3eb.tar.gz"):
        common.copy_file(
            root / "3rdparty" / archive, stage / "3rdparty" / archive
        )
    info = f"""qlitemd QtMarkdownView source package
=====================================

version: {version}
commit: {common.git_commit(root)}

This package contains the pure-Qt QtMarkdownView sub-package, its themes,
tests, litehtml/qlitehtml archives and local patches. It consumes the
prebuilt qlitemd core SDK via find_package(qlitemd CONFIG REQUIRED).

  cmake -S src/qt_markdown_view -B build -G Ninja \\
    -DCMAKE_PREFIX_PATH=/path/to/core-sdk/platform;/path/to/Qt \\
    -DQLITEMD_QT_ENABLE_RESVG=OFF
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
        stage = Path(tmp) / f"qlitemd-{version}-qt-markdown-view-src"
        stage_package(root, stage, version)
        archive = common.write_tar_gz(
            stage, out / f"qlitemd-{version}-qt-markdown-view-src.tar.gz",
            f"qlitemd-{version}-qt-markdown-view-src",
        )
    print(f"wrote {archive}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
