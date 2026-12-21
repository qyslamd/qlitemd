#!/usr/bin/env python3
"""Package the complete qlitemd repository source tree."""

from __future__ import annotations

import argparse
import subprocess
import tempfile
from pathlib import Path

import package_source_common as common

EXCLUDE_DIRS = (
    ".git",
    "build",
    "temp",
    "dist",
    "stage",
    ".cache",
    ".vs",
    ".codegraph",
    "docs/memory",
)
IGNORED_SUFFIXES = (".pyc", ".suo", ".user")


def list_files(root: Path) -> list[Path]:
    try:
        raw = subprocess.check_output(
            ["git", "-C", str(root), "ls-files", "-z", "--cached",
             "--others", "--exclude-standard"],
        )
        names = [p for p in raw.decode("utf-8").split("\0") if p]
        candidates = [root / name for name in names]
    except (OSError, subprocess.CalledProcessError):
        candidates = [p for p in root.rglob("*") if p.is_file()]
    result: list[Path] = []
    for path in candidates:
        if not path.is_file():
            continue
        rel = path.relative_to(root).as_posix()
        if rel in EXCLUDE_DIRS or any(
            rel == d or rel.startswith(d + "/") for d in EXCLUDE_DIRS
        ):
            continue
        if rel.endswith(IGNORED_SUFFIXES):
            continue
        if "/bin/" in rel and rel.startswith("apps/avalonia_md_viewer/"):
            continue
        if "/obj/" in rel and rel.startswith("apps/avalonia_md_viewer/"):
            continue
        if rel.startswith("apps/gpui_md_viewer/rust/target/"):
            continue
        result.append(path)
    return sorted(set(result))


def stage_package(root: Path, stage: Path, version: str) -> None:
    if stage.exists():
        shutil_rmtree(stage)
    stage.mkdir(parents=True)
    for path in list_files(root):
        rel = path.relative_to(root)
        dst = stage / rel
        dst.parent.mkdir(parents=True, exist_ok=True)
        common.copy_file(path, dst)
    info = f"""qlitemd full source package
==========================

version: {version}
commit: {common.git_commit(root)}

Complete repository source including core, QtMarkdownView sub-package and
all applications (qt_md_viewer, gpui_md_viewer, avalonia_md_viewer).
"""
    (stage / "PACKAGE-INFO.txt").write_text(info, encoding="utf-8")


def shutil_rmtree(path: Path) -> None:
    import shutil
    shutil.rmtree(path)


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
        stage = Path(tmp) / f"qlitemd-{version}-full-src"
        stage_package(root, stage, version)
        archive = common.write_tar_gz(
            stage, out / f"qlitemd-{version}-full-src.tar.gz",
            f"qlitemd-{version}-full-src",
        )
    print(f"wrote {archive}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
