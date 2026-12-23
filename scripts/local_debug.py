"""Run the native Debug CI build and unit gate without a GitHub runner.

From a clean checkout: python scripts/local_debug.py
Linux needs a C++17 toolchain and discoverable GLFW/OpenGL dependencies.
Windows needs VS 2022, GLFW installed with vcpkg for x64-windows, and
VCPKG_INSTALLATION_ROOT or VCPKG_ROOT. This script installs nothing.
Each invocation keeps a fresh build, JUnit XML and summary under build/.
"""

import os
from pathlib import Path
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]


def run(*args):
    print("+", *args, flush=True)
    subprocess.run(args, cwd=ROOT, check=True)


def native_config():
    if sys.platform == "win32":
        root = os.environ.get("VCPKG_INSTALLATION_ROOT") or os.environ.get("VCPKG_ROOT")
        if not root:
            raise SystemExit("Set VCPKG_INSTALLATION_ROOT or VCPKG_ROOT before configuring.")
        toolchain = Path(root).resolve() / "scripts/buildsystems/vcpkg.cmake"
        if not toolchain.is_file():
            raise SystemExit(f"Missing vcpkg toolchain: {toolchain}")
        return "windows-msvc-debug", [
            "-G", "Visual Studio 17 2022", "-A", "x64",
            f"-DCMAKE_TOOLCHAIN_FILE={toolchain}",
        ]
    if sys.platform.startswith("linux"):
        return "linux-debug", ["-DCMAKE_BUILD_TYPE=Debug"]
    raise SystemExit("Run on a native Windows or Linux host.")


def main():
    label, options = native_config()
    builds = ROOT / "build"
    builds.mkdir(exist_ok=True)
    build = Path(tempfile.mkdtemp(prefix=f"local-{label}-", dir=builds))
    print(f"Local evidence: {build}", flush=True)
    run("cmake", "-S", ROOT, "-B", build, *options, "-DENGINE_WARNINGS_AS_ERRORS=ON",
        "-DENGINE_BUILD_TESTS=ON", "-DENGINE_BUILD_SANDBOX=ON")
    run("cmake", "--build", build, "--config", "Debug", "--parallel", "2")
    junit = build / "unit.xml"
    run("ctest", "--test-dir", build, "-C", "Debug", "-L", "unit",
        "--output-on-failure", "--no-tests=error", "--repeat", "until-fail:2",
        "--output-junit", junit)
    run(sys.executable, ROOT / "scripts/ci_summary.py", "--label", label,
        "--build-dir", build, "--junit", junit, "--min-tests", "6",
        "--no-skips", "--json", build / "summary.json")


if __name__ == "__main__":
    try:
        main()
    except subprocess.CalledProcessError as error:
        sys.exit(error.returncode)
