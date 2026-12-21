#!/usr/bin/env python3
"""Validate and package the non-Qt qlitemd core SDK.

The SDK is staged by `cmake --install ... --component Development` plus
`--component Licenses` from a `QLITEMD_CORE_ONLY=ON` build. This script
validates every platform stage, adds CORE-SDK-INFO.txt, and writes one
deterministic multi-platform tar.gz plus a .sha256 file.

Usage:
  python scripts/package_core_sdk.py --version 0.9.0 \
      --stage win-x64=stage/win-x64 --stage linux-x64=stage/linux-x64 \
      --stage win-x86=stage/win-x86 --stage linux-arm64=stage/linux-arm64 \
      --out dist
"""

from __future__ import annotations

import argparse
import hashlib
import io
import sys
import tarfile
from pathlib import Path

PLATFORMS = ("win-x86", "win-x64", "linux-x64", "linux-arm64")

WINDOWS_REQUIRED = (
    "bin/qlitemd_mdhtml_c.dll",
    "bin/ratex_ffi.dll",
    "bin/merman_ffi.dll",
    "lib/qlitemd_mdhtml_c.lib",
    "include/qlitemd/mdhtml_c.h",
    "lib/cmake/qlitemd/qlitemdConfig.cmake",
    "lib/cmake/qlitemd/qlitemdConfigVersion.cmake",
    "LICENSE",
    "NOTICE",
    "licenses/md4c/LICENSE.md",
    "licenses/quickjs/LICENSE",
    "licenses/ratex/LICENSE",
    "licenses/merman/VERSION.md",
    "licenses/mathjax/LICENSE",
    "licenses/mermaid/LICENSE",
)

LINUX_REQUIRED = (
    "lib/libqlitemd_mdhtml_c.so",
    "lib/libratex_ffi.so",
    "lib/libmerman_ffi.so",
    "include/qlitemd/mdhtml_c.h",
    "lib/cmake/qlitemd/qlitemdConfig.cmake",
    "lib/cmake/qlitemd/qlitemdConfigVersion.cmake",
    "LICENSE",
    "NOTICE",
    "licenses/md4c/LICENSE.md",
    "licenses/quickjs/LICENSE",
    "licenses/ratex/LICENSE",
    "licenses/merman/VERSION.md",
    "licenses/mathjax/LICENSE",
    "licenses/mermaid/LICENSE",
)

WINDOWS_FORBIDDEN = (
    "lib/qlitemd_mdhtml.lib",
    "lib/md4c.lib",
    "lib/qjs.lib",
    "lib/ratex_ffi.dll.lib",
    "lib/merman_ffi.dll.lib",
)

LINUX_FORBIDDEN = (
    "lib/libqlitemd_mdhtml.a",
    "lib/libmd4c.a",
    "lib/libqjs.a",
)

WINDOWS_RESVG = (
    "bin/resvg.dll",
    "lib/resvg.dll.lib",
    "include/qlitemd/resvg.h",
    "licenses/resvg/VERSION.md",
)

LINUX_RESVG = (
    "lib/libresvg.so",
    "include/qlitemd/resvg.h",
    "licenses/resvg/VERSION.md",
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


def forbidden_files(platform: str) -> tuple[str, ...]:
    if platform not in PLATFORMS:
        raise PackagingError(
            f"unsupported platform {platform!r}; expected one of "
            + ", ".join(PLATFORMS)
        )
    return WINDOWS_FORBIDDEN if platform.startswith("win-") else LINUX_FORBIDDEN


def optional_resvg_files(platform: str) -> tuple[str, ...]:
    return WINDOWS_RESVG if platform.startswith("win-") else LINUX_RESVG


def validate_stage(stage: Path, platform: str) -> None:
    if not stage.is_dir():
        raise PackagingError(f"stage directory does not exist: {stage}")
    missing = [rel for rel in required_files(platform) if not (stage / rel).is_file()]
    if missing:
        raise PackagingError(
            f"stage for {platform} is missing required files: " + ", ".join(missing)
        )
    forbidden = [
        rel for rel in forbidden_files(platform) if (stage / rel).exists()
    ]
    if forbidden:
        raise PackagingError(
            f"stage for {platform} contains static/import files that must not "
            "be in the core SDK: " + ", ".join(forbidden)
        )
    present_resvg = [
        rel for rel in optional_resvg_files(platform) if (stage / rel).is_file()
    ]
    if present_resvg and len(present_resvg) != len(optional_resvg_files(platform)):
        missing_resvg = [
            rel for rel in optional_resvg_files(platform)
            if rel not in present_resvg
        ]
        raise PackagingError(
            f"stage for {platform} has an incomplete resvg component: missing "
            + ", ".join(missing_resvg)
        )


def info_text(version: str, platforms: tuple[str, ...]) -> str:
    lines = [
        "qlitemd core SDK",
        "================",
        f"version: {version}",
        "platforms: " + ", ".join(platforms),
        "usage:",
        "  Choose one platform directory as CMAKE_PREFIX_PATH.",
        "  find_package(qlitemd CONFIG REQUIRED)",
        "  target_link_libraries(app PRIVATE qlitemd::mdhtml_c)",
        "  # optional SVG rasterizer component:",
        "  if(TARGET qlitemd::resvg)",
        "    target_link_libraries(app PRIVATE qlitemd::resvg)",
        "  endif()",
        "  qlitemd_copy_runtime(app) # copies ratex/merman and linked resvg",
        "",
        "The SDK contains the C ABI shared library only; qlitemd::mdhtml is an",
        "internal repository target and is not part of this package.",
        "",
    ]
    return "\n".join(lines)


def archive_name(version: str) -> str:
    return f"qlitemd-{version}-core-sdk.tar.gz"


def _tarinfo(name: str, size: int, mode: int) -> tarfile.TarInfo:
    info = tarfile.TarInfo(name)
    info.size = size
    info.mode = mode
    info.mtime = 0
    info.uid = 0
    info.gid = 0
    info.uname = ""
    info.gname = ""
    return info


def package_sdk(stages: dict[str, Path], out: Path, version: str) -> Path:
    missing_platforms = [platform for platform in PLATFORMS if platform not in stages]
    if missing_platforms:
        raise PackagingError(
            "missing platform stages: " + ", ".join(missing_platforms)
        )
    unknown = sorted(set(stages) - set(PLATFORMS))
    if unknown:
        raise PackagingError("unknown platform stages: " + ", ".join(unknown))
    for platform in PLATFORMS:
        validate_stage(stages[platform], platform)

    out.mkdir(parents=True, exist_ok=True)
    root_name = f"qlitemd-{version}-core-sdk"
    archive = out / archive_name(version)
    with tarfile.open(archive, "w:gz", compresslevel=9) as bundle:
        info_bytes = info_text(version, PLATFORMS).encode("utf-8")
        bundle.addfile(
            _tarinfo(f"{root_name}/CORE-SDK-INFO.txt", len(info_bytes), 0o644),
            io.BytesIO(info_bytes),
        )
        for platform in PLATFORMS:
            stage = stages[platform]
            for path in sorted(stage.rglob("*")):
                if not path.is_file():
                    continue
                rel = path.relative_to(stage).as_posix()
                arcname = f"{root_name}/{platform}/{rel}"
                data = path.read_bytes()
                bundle.addfile(
                    _tarinfo(arcname, len(data), 0o755 if rel.startswith("bin/") else 0o644),
                    io.BytesIO(data),
                )
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    (out / f"{archive.name}.sha256").write_text(
        f"{digest}  {archive.name}\n", encoding="ascii"
    )
    return archive


def parse_stage(value: str) -> tuple[str, Path]:
    if "=" not in value:
        raise PackagingError(
            f"invalid --stage value {value!r}; expected <platform>=<directory>"
        )
    platform, directory = value.split("=", 1)
    if platform not in PLATFORMS:
        raise PackagingError(
            f"unsupported platform {platform!r}; expected one of "
            + ", ".join(PLATFORMS)
        )
    return platform, Path(directory)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--version", required=True, help="package version, e.g. 0.9.0")
    parser.add_argument(
        "--stage",
        action="append",
        required=True,
        metavar="PLATFORM=DIR",
        help="staged install prefix for one platform; pass once per platform",
    )
    parser.add_argument("--out", default=Path("dist"), type=Path)
    args = parser.parse_args(argv)
    try:
        stages: dict[str, Path] = {}
        for value in args.stage:
            platform, directory = parse_stage(value)
            if platform in stages:
                raise PackagingError(f"duplicate --stage for {platform}")
            stages[platform] = directory.resolve()
        archive = package_sdk(stages, args.out.resolve(), args.version)
    except PackagingError as exc:
        print(f"package_core_sdk: {exc}", file=sys.stderr)
        return 1
    print(f"wrote {archive}")
    print(f"wrote {archive}.sha256")
    return 0


if __name__ == "__main__":
    sys.exit(main())
