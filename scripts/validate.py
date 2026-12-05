#!/usr/bin/env python3
"""CyVitryx full validation: build, run all CTest suites + measurements, install package,
and verify a standalone find_package(CyVitryx CONFIG REQUIRED) consumer.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from build import ROOT, add_flavour_arguments, default_build_dir, find_cmake, run  # noqa: E402

CONSUMER_CMAKE = """cmake_minimum_required(VERSION 3.24)
project(CyVitryxConsumer LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
find_package(CyVitryx CONFIG REQUIRED)
message(STATUS "CyVitryx_SHADERS_DIR = ${CyVitryx_SHADERS_DIR}")
if(NOT EXISTS "${CyVitryx_SHADERS_DIR}/cyvitryx/UiComposite.slang")
  message(FATAL_ERROR "Installed CyVitryx Slang shader library missing!")
endif()
add_executable(consumer main.cpp)
target_link_libraries(consumer PRIVATE CyVitryx::CyVitryx)
if(WIN32 AND CyVitryx_TRACE_ENABLED)
    get_target_property(trace_type CyInsightLib::CyInsightLib TYPE)
    if(trace_type STREQUAL "SHARED_LIBRARY")
        add_custom_command(TARGET consumer POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_RUNTIME_DLLS:consumer> $<TARGET_FILE_DIR:consumer>
            COMMAND_EXPAND_LISTS)
    endif()
endif()
"""

CONSUMER_MAIN = """#include <cyvitryx/CyVitryx.h>
#include <cstdio>

int main() {
    cyvitryx::UiContext ui;
    ui.setDisplayMetrics({1280.0f, 720.0f, 1.0f, {}});
    auto panel = cyvitryx::widgets::createPanel(ui.tree(), ui.tree().root(), "ConsumerPanel");
    ui.tree().get(panel)->layout.width = cyvitryx::Length::px(300.0f);
    ui.tree().get(panel)->layout.height = cyvitryx::Length::px(120.0f);
    ui.tree().get(panel)->material = ui.materials().instantiate(ui.materials().frostedGlassId());
    ui.tree().get(panel)->hasCustomMaterial = true;
    ui.update(1.0f / 60.0f);
    cyvitryx::UiDrawList dl;
    ui.buildDrawList(dl);
    if (dl.primitives.empty() || dl.backdropPasses.empty()) return 1;
    std::printf("CyVitryx consumer OK: %zu primitives, shaders at %s\\n", dl.primitives.size(), CYVITRYX_SHADERS_DIR);
    return 0;
}
"""


def cache_value(build_dir: Path, key: str) -> str:
    """Value of `key` in the build's CMakeCache.txt ('' when absent)."""
    cache = build_dir / "CMakeCache.txt"
    if not cache.exists():
        return ""
    for line in cache.read_text(encoding="utf-8").splitlines():
        if line.startswith(key + ":") and "=" in line:
            return line.split("=", 1)[1].strip()
    return ""


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    add_flavour_arguments(ap)
    ap.add_argument("--install-prefix", default=str(ROOT / "build" / "install"))
    ap.add_argument("--skip-install", action="store_true")
    args = ap.parse_args()

    # Same flavour flags as build.py, forwarded explicitly, and the same build directory.
    build_cmd = [sys.executable, str(ROOT / "scripts" / "build.py"), "--config", args.config, "--measurements"]
    for flag, enabled in (("--gpu", args.gpu), ("--cyveyl", args.cyveyl), ("--asan", args.asan),
                          ("--trace", args.trace), ("--trace-fetch", args.trace_fetch)):
        if enabled:
            build_cmd.append(flag)
    if args.prefix_path:
        build_cmd += ["--prefix-path", args.prefix_path]
    if args.slang_dir:
        build_cmd += ["--slang-dir", args.slang_dir]
    if args.vk_layer_path:
        build_cmd += ["--vk-layer-path", args.vk_layer_path]
    prefix = Path(args.install_prefix).resolve()
    # --trace --trace-fetch may build against a CyInsightLib runtime fetched with FetchContent, which
    # cmake/CyInsight.cmake deliberately refuses to install. Install is then decided after the configure step.
    install_after_build = args.trace and args.trace_fetch and not args.skip_install
    if not args.skip_install and not install_after_build:
        build_cmd += ["--install", str(prefix)]
    run(build_cmd)

    build_dir = default_build_dir(args.gpu, args.cyveyl, args.asan, args.trace)
    if install_after_build:
        runtime_dir = cache_value(build_dir, "CyInsightLib_DIR")
        if runtime_dir and not runtime_dir.endswith("-NOTFOUND"):
            print(f"-- Installed CyInsightLib runtime used ({runtime_dir}): installing the traced package.")
            run([find_cmake(), "--install", str(build_dir), "--config", args.config, "--prefix", str(prefix)])
        else:
            print("-- NOTE: --trace --trace-fetch built against a FETCHED CyInsightLib runtime, which cannot be "
                  "installed (cmake/CyInsight.cmake refuses it): skipping the install and consumer checks, as with "
                  "--skip-install. To validate the installed traced package, install CyInsightLib 0.1.1 and run "
                  "--trace --prefix-path <its prefix> without --trace-fetch.")
            args.skip_install = True
    ctest = str(Path(find_cmake()).with_name("ctest.exe" if os.name == "nt" else "ctest"))
    env = dict(os.environ)
    if args.vk_layer_path:
        env["VK_ADD_LAYER_PATH"] = args.vk_layer_path
    run([ctest, "--test-dir", str(build_dir), "-C", args.config, "--output-on-failure", "-V"], env=env)

    if not args.skip_install:
        cmake = find_cmake()
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "src"
            src.mkdir()
            (src / "CMakeLists.txt").write_text(CONSUMER_CMAKE, encoding="utf-8")
            (src / "main.cpp").write_text(CONSUMER_MAIN, encoding="utf-8")
            bdir = Path(tmp) / "build"
            gen = ["-G", "Visual Studio 17 2022", "-A", "x64"] if os.name == "nt" else ["-G", "Ninja"]
            deps = [f"-D{line.split(':', 1)[0]}={line.split('=', 1)[1].strip()}"
                    for line in (build_dir / "CMakeCache.txt").read_text(encoding="utf-8").splitlines()
                    if line.startswith(("CySkalyr_DIR:", "CySokl_DIR:", "Cyveyl_DIR:", "Cyprisme_DIR:", "CyInsightLib_DIR:"))
                    and not line.split("=", 1)[1].strip().endswith("-NOTFOUND")]
            prefixes = f"{prefix};{args.prefix_path}" if args.prefix_path else str(prefix)
            run([cmake, "-S", str(src), "-B", str(bdir), *gen, f"-DCMAKE_PREFIX_PATH={prefixes}", *deps])
            run([cmake, "--build", str(bdir), "--config", args.config])
            exe = bdir / args.config / "consumer.exe" if os.name == "nt" else bdir / "consumer"
            run([str(exe)])

    print("\nCyVitryx validation PASSED")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except subprocess.CalledProcessError as e:
        print(f"\nCyVitryx validation FAILED: {e}", file=sys.stderr)
        sys.exit(1)
