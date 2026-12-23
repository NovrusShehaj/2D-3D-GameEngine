"""Run the P23-P25 streaming and sandbox gate without a GitHub runner.

Builds StreamingPolicyTests, StreamingTests, AITests, OpenWorldSandboxTests and
OpenWorld with warnings-as-errors, then runs the streaming/AI/sandbox CTest
entries and keeps the JUnit XML under build/. Windows needs VS 2022, GLFW
installed with vcpkg for x64-windows, and VCPKG_INSTALLATION_ROOT or VCPKG_ROOT.
Linux needs a C++17 toolchain and discoverable GLFW/OpenGL dependencies. This
script installs nothing. Pass --cmake when CMake is not on PATH. On Windows
machines with Smart App Control, newly built unsigned test executables may be
refused by the OS policy (CTest reports BAD_COMMAND / Not Run).

Examples:
  python scripts/local_sandbox_gate.py
  python scripts/local_sandbox_gate.py --config Release --build-dir build/local-sandbox
  python scripts/local_sandbox_gate.py --smoke-frames 120
"""

import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
GATE_TESTS = "^(streaming-policy|world-streaming|ai|openworld-traversal)$"
TARGETS = [
    "StreamingPolicyTests",
    "StreamingTests",
    "AITests",
    "OpenWorldSandboxTests",
    "OpenWorld",
]


def find_tool(name, explicit):
    candidates = []
    if explicit:
        candidates.append(Path(explicit))
    env = os.environ.get("CMAKE") if name == "cmake" else None
    if env:
        candidates.append(Path(env))
    on_path = shutil.which(name)
    if on_path:
        candidates.append(Path(on_path))
    if sys.platform == "win32":
        candidates.extend(
            [
                Path("C:/Program Files/CMake/bin/cmake.exe"),
                Path("C:/Program Files (x86)/CMake/bin/cmake.exe"),
            ]
        )
    for candidate in candidates:
        if candidate.is_file():
            return candidate
    raise SystemExit(f"Missing {name}. Pass --cmake <path-to-cmake> or add it to PATH.")


def companion_ctest(cmake):
    sibling = cmake.with_name("ctest.exe" if sys.platform == "win32" else "ctest")
    if sibling.is_file():
        return sibling
    found = shutil.which("ctest")
    if found:
        return Path(found)
    raise SystemExit(f"Missing ctest next to {cmake} and on PATH.")


def native_config(args):
    if sys.platform == "win32":
        root = args.vcpkg_root or os.environ.get("VCPKG_INSTALLATION_ROOT") or os.environ.get(
            "VCPKG_ROOT"
        )
        if not root:
            raise SystemExit("Set VCPKG_INSTALLATION_ROOT or VCPKG_ROOT before configuring.")
        toolchain = Path(root).resolve() / "scripts/buildsystems/vcpkg.cmake"
        if not toolchain.is_file():
            raise SystemExit(f"Missing vcpkg toolchain: {toolchain}")
        return "windows-msvc", [
            "-G",
            "Visual Studio 17 2022",
            "-A",
            "x64",
            f"-DCMAKE_TOOLCHAIN_FILE={toolchain}",
        ]
    if sys.platform.startswith("linux"):
        return "linux", [f"-DCMAKE_BUILD_TYPE={args.config}"]
    raise SystemExit("Run on a native Windows or Linux host.")


def run(*args, cwd=ROOT):
    print("+", *args, flush=True)
    subprocess.run(args, cwd=cwd, check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument(
        "--config",
        choices=["Debug", "Release"],
        default="Debug",
        help="build configuration (default: Debug)",
    )
    parser.add_argument(
        "--build-dir",
        help="build directory under build/ (default: fresh local-sandbox-* directory)",
    )
    parser.add_argument("--jobs", type=int, default=2, help="parallel build jobs (default: 2)")
    parser.add_argument(
        "--repeat",
        type=int,
        default=1,
        help="run each CTest entry until-fail N times (default: 1)",
    )
    parser.add_argument(
        "--smoke-frames",
        type=int,
        default=0,
        help="also run OpenWorld --demo --verify-budgets for this many frames",
    )
    parser.add_argument("--cmake", help="path to cmake executable")
    parser.add_argument("--vcpkg-root", help="vcpkg installation root (Windows)")
    args = parser.parse_args()

    cmake = find_tool("cmake", args.cmake)
    ctest = companion_ctest(cmake)
    label, options = native_config(args)

    builds = ROOT / "build"
    builds.mkdir(exist_ok=True)
    if args.build_dir:
        build = Path(args.build_dir)
        if not build.is_absolute():
            build = ROOT / build
        build.mkdir(parents=True, exist_ok=True)
    else:
        build = Path(tempfile.mkdtemp(prefix=f"local-sandbox-{label}-", dir=builds))
    print(f"Local sandbox evidence: {build}", flush=True)

    run(
        cmake,
        "-S",
        ROOT,
        "-B",
        build,
        *options,
        "-DENGINE_WARNINGS_AS_ERRORS=ON",
        "-DENGINE_BUILD_TESTS=ON",
        "-DENGINE_BUILD_SANDBOX=ON",
    )
    run(
        cmake,
        "--build",
        build,
        "--config",
        args.config,
        "--target",
        *TARGETS,
        "--parallel",
        str(args.jobs),
    )
    junit = build / "streaming-sandbox.xml"
    ctest_args = [
        ctest,
        "--test-dir",
        build,
        "-C",
        args.config,
        "-R",
        GATE_TESTS,
        "--output-on-failure",
        "--no-tests=error",
        "--output-junit",
        junit,
    ]
    if args.repeat > 1:
        ctest_args.extend(["--repeat", f"until-fail:{args.repeat}"])
    run(*ctest_args)

    if args.smoke_frames > 0:
        exe = build / (Path(args.config) if sys.platform == "win32" else Path(".")) / "OpenWorld"
        if sys.platform == "win32":
            exe = exe.with_suffix(".exe")
        if not exe.is_file():
            raise SystemExit(f"OpenWorld executable not found: {exe}")
        smoke = subprocess.run(
            [
                str(exe),
                "--demo",
                "--frames",
                str(args.smoke_frames),
                "--verify-budgets",
                "--null-audio",
                "--check-resources",
                "--fps",
                "60",
            ],
            cwd=exe.parent,
        )
        if smoke.returncode == 77:
            print("OpenWorld smoke skipped: no display available", flush=True)
        elif smoke.returncode != 0:
            raise SystemExit(smoke.returncode)
    print(f"Streaming/sandbox gate passed; JUnit: {junit}", flush=True)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except subprocess.CalledProcessError as error:
        sys.exit(error.returncode)
