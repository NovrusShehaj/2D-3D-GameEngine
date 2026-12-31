#!/usr/bin/env python3
"""Install, relocate and consume the actual SDK from independent source/build trees."""

import argparse
from pathlib import Path
import shutil
import subprocess


ROOT = Path(__file__).resolve().parents[1]


def run(command, *, expected_error=None):
    print("+", subprocess.list2cmdline([str(arg) for arg in command]), flush=True)
    result = subprocess.run([str(arg) for arg in command], check=False, timeout=300,
                            text=True, errors="replace", capture_output=True)
    print(result.stdout, end="")
    print(result.stderr, end="")
    if expected_error is not None:
        if result.returncode == 0 or expected_error not in result.stdout + result.stderr:
            raise RuntimeError(f"negative control did not reject with {expected_error!r}")
    elif result.returncode != 0:
        raise subprocess.CalledProcessError(result.returncode, command)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, required=True)
    parser.add_argument("--work", type=Path, required=True, help="must not exist")
    parser.add_argument("--config", default="Release", choices=("Debug", "Release"))
    parser.add_argument("--generator")
    parser.add_argument("--architecture")
    parser.add_argument("--desktop", action="store_true",
                        help="also require the default desktop Engine consumer")
    parser.add_argument("--desktop-cmake-arg", action="append", default=[],
                        help="desktop-only CMake option (e.g. vcpkg toolchain)")
    args = parser.parse_args()
    build, work = args.build_dir.resolve(strict=True), args.work.resolve()
    work.mkdir(parents=True, exist_ok=False)
    stage, prefix = work / "original SDK", work / "relocated SDK"
    run(["cmake", "--install", build, "--config", args.config, "--prefix", stage])
    stage.rename(prefix)
    candidates = list(prefix.rglob("GameEngineConfig.cmake"))
    if len(candidates) != 1:
        raise RuntimeError("relocated SDK must contain exactly one GameEngineConfig.cmake")
    package_dir = candidates[0].parent

    common = [f"-DCMAKE_BUILD_TYPE={args.config}", f"-DGameEngine_DIR={package_dir.as_posix()}",
              "-DCMAKE_FIND_USE_PACKAGE_REGISTRY=FALSE",
              "-DCMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY=FALSE"]
    if args.generator:
        common += ["-G", args.generator]
    if args.architecture:
        common += ["-A", args.architecture]
    offline = ["-DCMAKE_DISABLE_FIND_PACKAGE_OpenGL=ON",
               "-DCMAKE_DISABLE_FIND_PACKAGE_glfw3=ON", "-DFETCHCONTENT_FULLY_DISCONNECTED=ON"]

    def consume(kind, source, extra):
        copied = work / f"{kind} consumer source"
        target_build = work / f"{kind} consumer build"
        shutil.copytree(source, copied)
        checker = copied / "CheckSdkTargets.cmake"
        shutil.copy2(ROOT / "tests/contracts/CheckSdkTargets.cmake", checker)
        run(["cmake", "-S", copied, "-B", target_build, *common, *extra,
             f"-DSDK_TEST_PREFIX={prefix.as_posix()}", f"-DSDK_TEST_IMPORT_CHECK={checker.as_posix()}"])
        run(["cmake", "--build", target_build, "--config", args.config, "--parallel", "2"])
        run(["ctest", "--test-dir", target_build, "-C", args.config,
             "--output-on-failure", "--no-tests=error", "--output-junit",
             work / f"{kind}.xml"])

    consume("simulation", ROOT / "tests/contracts/headless", offline)
    if args.desktop:
        consume("desktop", ROOT / "tests/consumer", args.desktop_cmake_arg)
    else:
        # A consumer expecting the legacy desktop SDK must fail at configure,
        # not generation/link time, with a clear actionable message.
        for name, request in (("default", ""), ("explicit-engine", " COMPONENTS Engine")):
            src = work / f"negative {name}"
            src.mkdir()
            (src / "CMakeLists.txt").write_text(
                "cmake_minimum_required(VERSION 3.21)\n"
                "project(InvalidDesktopConsumer LANGUAGES CXX)\n"
                f"find_package(GameEngine 0.1 REQUIRED{request})\n",
                encoding="utf-8")
            run(["cmake", "-S", src, "-B", work / f"negative {name} build", *common, *offline],
                expected_error="Simulation-only SDK")
    print("Relocated installed SDK contract passed.", flush=True)


if __name__ == "__main__":
    main()
