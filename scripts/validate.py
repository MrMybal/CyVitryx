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
from build import ROOT, find_cmake, run  # noqa: E402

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


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--gpu", action="store_true")
    ap.add_argument("--cyveyl", action="store_true")
    ap.add_argument("--slang-dir", default=os.environ.get("SLANG_DIR", ""))
    ap.add_argument("--vk-layer-path", default=os.environ.get("CYVITRYX_VK_LAYER_PATH", ""))
    ap.add_argument("--config", default="Release")
    ap.add_argument("--install-prefix", default=str(ROOT / "build" / "install"))
    ap.add_argument("--skip-install", action="store_true")
    args = ap.parse_args()

    build_cmd = [sys.executable, str(ROOT / "scripts" / "build.py"), "--config", args.config, "--measurements"]
    if args.gpu:
        build_cmd.append("--gpu")
    if args.cyveyl:
        build_cmd.append("--cyveyl")
    if args.slang_dir:
        build_cmd += ["--slang-dir", args.slang_dir]
    if args.vk_layer_path:
        build_cmd += ["--vk-layer-path", args.vk_layer_path]
    prefix = Path(args.install_prefix)
    if not args.skip_install:
        build_cmd += ["--install", str(prefix)]
    run(build_cmd)

    suffix = "gpu" if args.gpu else ("cyveyl" if args.cyveyl else "release")
    build_dir = ROOT / "build" / f"{'windows-x64' if os.name == 'nt' else 'portable'}-{suffix}"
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
                    if line.startswith(("CySkalyr_DIR:", "CySokl_DIR:", "Cyveyl_DIR:", "Cyprisme_DIR:"))]
            run([cmake, "-S", str(src), "-B", str(bdir), *gen, f"-DCMAKE_PREFIX_PATH={prefix}", *deps])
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
