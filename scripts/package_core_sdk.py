#!/usr/bin/env python3
"""Validate and package the non-Qt qlitemd core SDK.

The SDK is staged by `cmake --install ... --component Development` plus
`--component Licenses` from a `QLITEMD_CORE_ONLY=ON` build. This script
checks the required runtime/static libraries, headers, CMake package files
and licenses for the target platform, adds CORE-SDK-INFO.txt, and writes a
deterministic zip plus a .sha256 file.

Usage:
  python scripts/package_core_sdk.py --version 0.9.0 \
      --platform linux-x64 --stage stage --out dist
"""

from __future__ import annotations

import argparse
import hashlib
import sys
import zipfile
from pathlib import Path

PLATFORMS = ("win-x86", "win-x64", "linux-x64", "linux-arm64")

WINDOWS_REQUIRED = (
    "bin/qlitemd_mdhtml_c.dll",
    "bin/ratex_ffi.dll",
    "bin/merman_ffi.dll",
    "bin/resvg.dll",
    "lib/qlitemd_mdhtml_c.lib",
    "lib/ratex_ffi.dll.lib",
    "lib/merman_ffi.dll.lib",
    "lib/resvg.dll.lib",
    "lib/qlitemd_mdhtml.lib",
    "lib/md4c.lib",
    "lib/qjs.lib",
    "include/qlitemd/mdhtml_c.h",
    "include/qlitemd/md_pipeline.h",
    "include/qlitemd/md_types.h",
    "lib/cmake/qlitemd/qlitemdConfig.cmake",
    "lib/cmake/qlitemd/qlitemdConfigVersion.cmake",
    "licenses/quickjs/LICENSE",
    "licenses/md4c/LICENSE.md",
    "licenses/ratex/LICENSE",
    "licenses/merman/VERSION.md",
    "licenses/resvg/VERSION.md",
    "LICENSE",
    "NOTICE",
)

LINUX_REQUIRED = (
    "lib/libqlitemd_mdhtml_c.so",
    "lib/libratex_ffi.so",
    "lib/libmerman_ffi.so",
    "lib/libresvg.so",
    "lib/libqlitemd_mdhtml.a",
    "lib/libmd4c.a",
    "lib/libqjs.a",
    "include/qlitemd/mdhtml_c.h",
    "include/qlitemd/md_pipeline.h",
    "include/qlitemd/md_types.h",
    "lib/cmake/qlitemd/qlitemdConfig.cmake",
    "lib/cmake/qlitemd/qlitemdConfigVersion.cmake",
    "licenses/quickjs/LICENSE",
    "licenses/md4c/LICENSE.md",
    "licenses/ratex/LICENSE",
    "licenses/merman/VERSION.md",
    "licenses/resvg/VERSION.md",
    "LICENSE",
    "NOTICE",
)


class PackagingError(Exception):
    """Raised when the staged SDK or requested platform is invalid."""


def required_files(platform: str) -> tuple[str, ...]:
    if platform not in PLATFORMS:
        raise PackagingError(
            f"unsupported platform {platform!r}; expected one of "
            + ", ".join(PLATFORMS)
        )
    return WINDOWS_REQUIRED if platform.startswith("win-") else LINUX_REQUIRED


def validate_stage(stage: Path, platform: str) -> None:
    if not stage.is_dir():
        raise PackagingError(f"stage directory does not exist: {stage}")
    missing = [rel for rel in required_files(platform) if not (stage / rel).is_file()]
    if missing:
        raise PackagingError(
            f"stage for {platform} is missing required files: " + ", ".join(missing)
        )


def info_text(version: str, platform: str) -> str:
    return "\n".join(
        [
            "qlitemd core SDK",
            "================",
            f"version: {version}",
            f"platform: {platform}",
            "usage:",
            "  find_package(qlitemd CONFIG REQUIRED)",
            "  target_link_libraries(app PRIVATE qlitemd::mdhtml)   # C++ static core",
            "  target_link_libraries(app PRIVATE qlitemd::mdhtml_c) # C ABI shared library",
            "",
        ]
    )


def archive_name(version: str, platform: str) -> str:
    return f"qlitemd-{version}-core-sdk-{platform}.zip"


def package_sdk(stage: Path, out: Path, version: str, platform: str) -> Path:
    validate_stage(stage, platform)
    out.mkdir(parents=True, exist_ok=True)
    root_name = f"qlitemd-{version}-core-sdk-{platform}"
    archive = out / archive_name(version, platform)
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as bundle:
        for path in sorted(stage.rglob("*")):
            if path.is_file():
                arcname = f"{root_name}/{path.relative_to(stage).as_posix()}"
                bundle.write(path, arcname)
        bundle.writestr(f"{root_name}/CORE-SDK-INFO.txt",
                        info_text(version, platform))
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    (out / f"{archive.name}.sha256").write_text(
        f"{digest}  {archive.name}\n", encoding="ascii"
    )
    return archive


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--version", required=True, help="package version, e.g. 0.9.0")
    parser.add_argument("--platform", required=True, choices=PLATFORMS)
    parser.add_argument("--stage", required=True, type=Path,
                        help="install prefix containing bin/lib/include/licenses")
    parser.add_argument("--out", default=Path("dist"), type=Path)
    args = parser.parse_args(argv)
    try:
        archive = package_sdk(
            args.stage.resolve(), args.out.resolve(), args.version, args.platform
        )
    except PackagingError as exc:
        print(f"package_core_sdk: {exc}", file=sys.stderr)
        return 1
    print(f"wrote {archive}")
    print(f"wrote {archive}.sha256")
    return 0


if __name__ == "__main__":
    sys.exit(main())
