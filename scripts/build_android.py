#!/usr/bin/env python3
"""Cross-compile CyVitryx for Android ARM64 (arm64-v8a, API 28+) using Android NDK toolchain."""
from __future__ import annotations

import argparse
import os
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from build import ROOT, find_cmake, run  # noqa: E402


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--ndk", default=os.environ.get("ANDROID_NDK_HOME", os.environ.get("ANDROID_NDK", "")))
    ap.add_argument("--abi", default="arm64-v8a")
    ap.add_argument("--api", default="28")
    ap.add_argument("--cysokl-dir", required=True, help="Path to Android CySokl lib/cmake/CySokl")
    ap.add_argument("--cyskalyr-dir", required=True, help="Path to Android CySkalyr lib/cmake/CySkalyr")
    ap.add_argument("--install-prefix", default=str(ROOT / "build" / "install-android-arm64-v8a"))
    args = ap.parse_args()

    if not args.ndk:
        sys.exit("Set --ndk or ANDROID_NDK_HOME to your Android NDK path")
    toolchain = Path(args.ndk) / "build" / "cmake" / "android.toolchain.cmake"
    if not toolchain.exists():
        sys.exit(f"Android toolchain not found at {toolchain}")

    cmake = find_cmake()
    build_dir = ROOT / "build" / f"android-{args.abi}"
    run([
        cmake, "-S", str(ROOT), "-B", str(build_dir), "-G", "Ninja",
        f"-DCMAKE_TOOLCHAIN_FILE={toolchain}",
        f"-DANDROID_ABI={args.abi}",
        f"-DANDROID_PLATFORM=android-{args.api}",
        "-DCMAKE_BUILD_TYPE=Release",
        f"-DCySokl_DIR={args.cysokl_dir}",
        f"-DCySkalyr_DIR={args.cyskalyr_dir}",
        "-DCYVITRYX_BUILD_TESTS=ON",
    ])
    run([cmake, "--build", str(build_dir), "--parallel"])
    run([cmake, "--install", str(build_dir), "--prefix", args.install_prefix])
    return 0


if __name__ == "__main__":
    sys.exit(main())
