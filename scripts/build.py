#!/usr/bin/env python3
"""CyVitryx build helper (optional CyInsightLib tracing).

Every CYVITRYX_* option is passed explicitly ON/OFF, so a flag dropped between two runs (for instance
--asan) never stays enabled from the CMake cache. The default build directory encodes the flavour:
build/<platform>-<gpu|cyveyl|asan...|release>[-trace].

Examples:
  python scripts/build.py                                    # Release, CPU tests + examples
  python scripts/build.py --measurements                     # + measurements
  python scripts/build.py --gpu --vk-layer-path <vvl_dir>    # + VulkanRunner headless GPU parity (+ measurements)
  python scripts/build.py --cyveyl                           # + CyVitryx::CyveylExtension (experimental)
  python scripts/build.py --asan                             # AddressSanitizer build (build/<platform>-asan)
  python scripts/build.py --trace --prefix-path <cyinsight>  # CyInsightLib instrumentation
  python scripts/build.py --install build/install            # + cmake --install
"""
from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def find_cmake() -> str:
    exe = shutil.which("cmake")
    if exe:
        return exe
    for base in (os.environ.get("ProgramFiles", r"C:\Program Files"), os.environ.get("ProgramFiles(x86)", "")):
        for edition in ("Community", "Professional", "Enterprise", "BuildTools"):
            cand = (Path(base) / "Microsoft Visual Studio" / "2022" / edition / "Common7" / "IDE" /
                    "CommonExtensions" / "Microsoft" / "CMake" / "CMake" / "bin" / "cmake.exe")
            if cand.exists():
                return str(cand)
    sys.exit("cmake not found (install CMake >= 3.24 or Visual Studio 2022)")


def run(cmd: list[str], env: dict[str, str] | None = None) -> None:
    print("+", " ".join(cmd), flush=True)
    subprocess.run(cmd, check=True, env=env)


def on_off(flag: bool) -> str:
    return "ON" if flag else "OFF"


def flavour_suffix(gpu: bool = False, cyveyl: bool = False, asan: bool = False, trace: bool = False) -> str:
    """Build-directory suffix shared with validate.py and matching the CMake presets' binaryDir."""
    parts = [name for name, enabled in (("gpu", gpu), ("cyveyl", cyveyl), ("asan", asan)) if enabled] or ["release"]
    if trace:
        parts.append("trace")
    return "-".join(parts)


def default_build_dir(gpu: bool = False, cyveyl: bool = False, asan: bool = False, trace: bool = False) -> Path:
    platform = "windows-x64" if os.name == "nt" else "portable"
    return ROOT / "build" / f"{platform}-{flavour_suffix(gpu, cyveyl, asan, trace)}"


def add_flavour_arguments(ap: argparse.ArgumentParser) -> None:
    ap.add_argument("--gpu", action="store_true", help="CYVITRYX_BUILD_GPU_TESTS=ON (+ measurements)")
    ap.add_argument("--cyveyl", action="store_true", help="CYVITRYX_ENABLE_CYVEYL=ON")
    ap.add_argument("--asan", action="store_true", help="CYVITRYX_SANITIZE_ADDRESS=ON")
    ap.add_argument("--trace", action="store_true", help="CYVITRYX_TRACE=ON (CyInsightLib instrumentation)")
    ap.add_argument("--trace-fetch", action="store_true",
                    help="CYVITRYX_TRACE_FETCH=ON: allow fetching the pinned CyInsightLib when none is installed")
    ap.add_argument("--prefix-path", default="", help="Optional CMAKE_PREFIX_PATH for installed dependency packages")
    ap.add_argument("--slang-dir", default=os.environ.get("SLANG_DIR", ""))
    ap.add_argument("--vk-layer-path", default=os.environ.get("CYVITRYX_VK_LAYER_PATH", ""))
    ap.add_argument("--config", default="Release")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--build-dir", default=None)
    ap.add_argument("--generator", default="Visual Studio 17 2022" if os.name == "nt" else "Ninja")
    add_flavour_arguments(ap)
    ap.add_argument("--measurements", action="store_true", help="CYVITRYX_BUILD_MEASUREMENTS=ON")
    ap.add_argument("--no-tests", action="store_true", help="CYVITRYX_BUILD_TESTS=OFF")
    ap.add_argument("--no-examples", action="store_true", help="CYVITRYX_BUILD_EXAMPLES=OFF")
    ap.add_argument("--install", default=None, help="Install prefix (runs cmake --install)")
    args = ap.parse_args()

    cmake = find_cmake()
    build_dir = Path(args.build_dir) if args.build_dir else default_build_dir(args.gpu, args.cyveyl, args.asan, args.trace)
    cfg = [cmake, "-S", str(ROOT), "-B", str(build_dir), "-G", args.generator]
    if args.generator.startswith("Visual Studio"):
        cfg += ["-A", "x64"]
    else:
        cfg += [f"-DCMAKE_BUILD_TYPE={args.config}"]
    # Every option explicitly ON/OFF: nothing is inherited from a previous configure of the same directory.
    cfg += [
        f"-DCYVITRYX_BUILD_TESTS={on_off(not args.no_tests)}",
        f"-DCYVITRYX_BUILD_EXAMPLES={on_off(not args.no_examples)}",
        f"-DCYVITRYX_BUILD_MEASUREMENTS={on_off(args.gpu or args.measurements)}",
        f"-DCYVITRYX_BUILD_GPU_TESTS={on_off(args.gpu)}",
        f"-DCYVITRYX_ENABLE_CYVEYL={on_off(args.cyveyl)}",
        f"-DCYVITRYX_SANITIZE_ADDRESS={on_off(args.asan)}",
        f"-DCYVITRYX_TRACE={on_off(args.trace)}",
        f"-DCYVITRYX_TRACE_FETCH={on_off(args.trace_fetch)}",
        f"-DCYVITRYX_VK_LAYER_PATH={args.vk_layer_path}",
    ]
    if args.slang_dir:
        cfg += [f"-DCYVITRYX_SLANG_DIR={args.slang_dir}"]
    if args.prefix_path:
        cfg += [f"-DCMAKE_PREFIX_PATH={args.prefix_path}"]

    run(cfg)
    run([cmake, "--build", str(build_dir), "--config", args.config, "--parallel"])
    if args.install:
        run([cmake, "--install", str(build_dir), "--config", args.config, "--prefix", args.install])
    return 0


if __name__ == "__main__":
    sys.exit(main())
