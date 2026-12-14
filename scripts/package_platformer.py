#!/usr/bin/env python3
"""Package and verify the Lumen Leap (Platformer2D) vertical slice.

Layout of the package (relative asset root, no installer):
  LumenLeap-<version>-<platform>/
    Platformer2D[.exe]          the game (engine linked statically)
    lib/                        bundled non-system shared libraries, if any (Linux)
    assets/platformer/...       content: levels, art, audio, bundled demo recording
    LICENSE, THIRD_PARTY.md, README.txt
    licenses/                   third-party notices for code compiled into the binary

The executable finds its content at <exe>/assets (AssetManager::ResolveRoot), so
the folder runs from any working directory.

Usage:
  python3 scripts/package_platformer.py --build-dir build/package [--out build/package]
  python3 scripts/package_platformer.py --build-dir build/package --verify
  python3 scripts/package_platformer.py --build-dir build/release --runtime system

C++ runtime (ENG-P0-001): the choice is explicit. --runtime build (default)
uses what the build directory was configured with (ENGINE_STATIC_CXX_RUNTIME,
ON in the `package` preset); --runtime static or --runtime system asserts it.
On Linux the script checks the executable's actual linkage with ldd and fails
on any mismatch. A static runtime package is self-contained; a system runtime
package records the minimum GLIBCXX version it needs in README.txt.

--verify extracts the archive into a fresh temporary directory, checks that no
development files are present, checks shared-library resolution (Linux: ldd),
and runs the bundled demo to victory from an unrelated working directory with
--check-resources. It exits nonzero on any failure; with no display the run
step is reported as SKIPPED (exit 77), never as a pass.
"""
import argparse
import hashlib
import os
import pathlib
import platform
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import zipfile

ROOT = pathlib.Path(__file__).resolve().parents[1]
# Libraries every desktop Linux provides; anything else is bundled into lib/.
SYSTEM_LIBRARIES = re.compile(
    r"^(linux-vdso|ld-linux|libc|libm|libdl|libpthread|librt|libgcc_s|libstdc\+\+|libGL|"
    r"libGLX|libGLdispatch|libEGL|libOpenGL|libX11|libxcb|libXau|libXdmcp|libXext|"
    r"libXrandr|libXinerama|libXcursor|libXi|libXrender|libXfixes|libwayland|libxkbcommon|"
    r"libdecor|libffi|libasound|libpulse|libjack|libpipewire)")
DEVELOPMENT_PATTERNS = (".cpp", ".hpp", ".h", ".c", ".py", ".cmake", "CMakeLists.txt", ".o",
                        ".a", ".pdb", ".lib")


def version():
    text = (ROOT / "CMakeLists.txt").read_text()
    match = re.search(r"project\(GameEngine VERSION ([0-9.]+)", text)
    return match.group(1) if match else "0.0.0"


def platform_tag():
    system = platform.system().lower()
    machine = platform.machine().lower().replace("amd64", "x86_64")
    names = {"linux": "linux", "windows": "windows", "darwin": "macos"}
    return f"{names.get(system, system)}-{machine}"


def executable(build_dir):
    for name in ("Platformer2D", "Platformer2D.exe"):
        for candidate in (build_dir / name, build_dir / "Release" / name):
            if candidate.is_file():
                return candidate
    raise SystemExit(f"Platformer2D not found in {build_dir}; build the release preset first")


def ldd(binary):
    if platform.system() != "Linux":
        return []
    result = subprocess.run(["ldd", str(binary)], capture_output=True, text=True, check=False)
    entries = []
    for line in result.stdout.splitlines():
        line = line.strip()
        # The dynamic loader is printed as a path (/lib64/ld-linux...): match its name.
        name = os.path.basename(line.split()[0]) if line else ""
        path = None
        if "=>" in line:
            target = line.split("=>", 1)[1].strip().split(" (")[0]
            path = None if target == "not found" else target
        entries.append((name, path, "not found" in line))
    return entries


def configured_runtime(build_dir):
    """'static' or 'system' from the build's CMake cache, or None without one."""
    cache = build_dir / "CMakeCache.txt"
    if not cache.is_file():
        return None
    for line in cache.read_text(errors="replace").splitlines():
        if line.startswith("ENGINE_STATIC_CXX_RUNTIME:"):
            value = line.split("=", 1)[1].strip().upper()
            return "static" if value in ("ON", "1", "TRUE", "YES", "Y") else "system"
    return "system"


def linked_runtime(binary):
    """What the executable actually links: 'system' if libstdc++ is a dependency."""
    if platform.system() != "Linux":
        return None
    names = [name for name, _, _ in ldd(binary)]
    return "system" if any(name.startswith("libstdc++") for name in names) else "static"


def required_glibcxx(binary):
    """Highest GLIBCXX symbol version the executable needs (Linux, best effort)."""
    try:
        result = subprocess.run(["objdump", "-T", str(binary)], capture_output=True, text=True,
                                check=False)
    except OSError:
        return None
    versions = re.findall(r"GLIBCXX_([0-9]+(?:\.[0-9]+)*)", result.stdout)
    if not versions:
        return None
    return "GLIBCXX_" + max(versions, key=lambda v: tuple(int(p) for p in v.split(".")))


def resolve_runtime(requested, build_dir, binary):
    configured = configured_runtime(build_dir)
    if requested == "build":
        if configured is None:
            raise SystemExit(f"{build_dir} has no CMakeCache.txt; pass --runtime static|system")
        expected = configured
    else:
        expected = requested
        if configured is not None and configured != expected:
            raise SystemExit(
                f"--runtime {expected} requested, but {build_dir} was configured with "
                f"ENGINE_STATIC_CXX_RUNTIME={'ON' if configured == 'static' else 'OFF'}; "
                "use the `package` preset for a static runtime")
    if expected == "static" and platform.system() != "Linux":
        raise SystemExit("--runtime static is a Linux GCC/Clang packaging option")
    actual = linked_runtime(binary)
    if actual is not None and actual != expected:
        raise SystemExit(f"{binary} links the C++ runtime as '{actual}', but '{expected}' "
                         "was declared; reconfigure and rebuild before packaging")
    return expected


def stage(build_dir, out_dir, runtime_request="build"):
    name = f"LumenLeap-{version()}-{platform_tag()}"
    target = out_dir / name
    if target.exists():
        shutil.rmtree(target)
    target.mkdir(parents=True)
    binary = executable(build_dir)
    runtime = resolve_runtime(runtime_request, build_dir, binary)
    if runtime == "static":
        runtime_note = "C++ runtime: static (libstdc++/libgcc are linked into the executable).\n"
    else:
        needed = required_glibcxx(binary) if platform.system() == "Linux" else None
        runtime_note = ("C++ runtime: system (the target's libstdc++ is used"
                        + (f"; it must provide {needed} or newer" if needed else "") + ").\n")
    shutil.copy2(binary, target / binary.name)
    shutil.copytree(ROOT / "samples" / "Platformer2D" / "assets", target / "assets")
    shutil.rmtree(target / "assets" / "platformer" / "tools", ignore_errors=True)
    for document in ("LICENSE", "THIRD_PARTY.md"):
        shutil.copy2(ROOT / document, target / document)
    licenses = target / "licenses"
    licenses.mkdir()
    for library in ("glad", "stb", "picojson", "font8x8", "miniaudio"):
        source = ROOT / "third_party" / library / "LICENSE"
        if source.is_file():
            shutil.copy2(source, licenses / f"{library}-LICENSE")
    # Notices for code linked into the game (GLM is no longer a dependency).
    for notice in ("GLFW.txt", "Khronos.txt"):
        source = ROOT / "docs" / "dependency-notices" / notice
        if source.is_file():
            shutil.copy2(source, licenses / notice)
    bundled = []
    for library, path, missing in ldd(binary):
        if missing:
            raise SystemExit(f"{binary} has an unresolved dependency: {library}")
        if path and not SYSTEM_LIBRARIES.match(library):
            (target / "lib").mkdir(exist_ok=True)
            shutil.copy2(path, target / "lib" / library)
            bundled.append(library)
    (target / "README.txt").write_text(
        "Lumen Leap - GameEngine 2D vertical slice\n\n"
        f"Run ./{binary.name} from this folder or any other directory; content is read\n"
        "from the assets/ folder next to the executable.\n\n"
        "Controls: arrows/A-D move, Space/Z/Up jump, Down/S drop through planks,\n"
        "Esc/P pause, Enter confirm. Gamepad: stick/d-pad, A jump, Start pause, B back.\n"
        f"Options: ./{binary.name} --help   (for example --demo plays the bundled replay)\n\n"
        "Saves and key bindings are stored in the per-user data directory\n"
        "(Linux: ~/.local/share/LumenLeap, macOS: ~/Library/Application Support/LumenLeap,\n"
        "Windows: %APPDATA%\\LumenLeap).\n\n"
        "Licensed under the MIT License (LICENSE). Third-party notices: THIRD_PARTY.md and\n"
        "licenses/.\n" + runtime_note +
        (f"Bundled libraries in lib/: {', '.join(bundled)}\n" if bundled else ""))
    if platform.system() == "Windows":
        archive = out_dir / f"{name}.zip"
        with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as output:
            for file in sorted(target.rglob("*")):
                output.write(file, file.relative_to(out_dir))
    else:
        archive = out_dir / f"{name}.tar.gz"
        with tarfile.open(archive, "w:gz") as output:
            output.add(target, arcname=name)
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    (out_dir / f"{archive.name}.sha256").write_text(f"{digest}  {archive.name}\n")
    print(f"packaged {archive} sha256={digest} runtime={runtime} bundled={bundled or 'none'}")
    return archive, name


def has_display():
    if platform.system() != "Linux":
        return True
    return bool(os.environ.get("DISPLAY") or os.environ.get("WAYLAND_DISPLAY"))


def verify(archive, name):
    failures = []
    with tempfile.TemporaryDirectory(prefix="lumen-leap-verify-") as temp:
        temp = pathlib.Path(temp)
        if archive.suffix == ".zip":
            with zipfile.ZipFile(archive) as source:
                source.extractall(temp)
        else:
            with tarfile.open(archive) as source:
                source.extractall(temp, filter="data")
        package = temp / name
        binary = next((package / n for n in ("Platformer2D", "Platformer2D.exe")
                       if (package / n).is_file()), None)
        if binary is None:
            failures.append("executable missing from the package")
        for file in package.rglob("*"):
            if file.is_file() and file.name.endswith(DEVELOPMENT_PATTERNS):
                failures.append(f"development file in package: {file.relative_to(package)}")
        for required in ("LICENSE", "THIRD_PARTY.md", "README.txt",
                         "assets/platformer/demo.rec", "assets/platformer/levels/level1.json",
                         "assets/platformer/levels/level2.json", "assets/platformer/music.ogg"):
            if not (package / required).is_file():
                failures.append(f"missing {required}")
        if binary is not None:
            for library, path, missing in ldd(binary):
                if missing:
                    failures.append(f"unresolved library {library}")
                elif path and str(ROOT) in path:
                    failures.append(f"library resolved from the source tree: {path}")
            work = temp / "elsewhere"
            work.mkdir()
            environment = {k: v for k, v in os.environ.items() if k != "ENGINE_ASSET_ROOT"}
            environment["XDG_DATA_HOME"] = str(temp / "userdata")
            command = [str(binary), "--skip-without-display", "--demo", "--exit-on-victory",
                       "--check-resources", "--null-audio", "--uncapped", "--size", "640x360"]
            if not has_display():
                print("SKIPPED: no display for the packaged run")
                return 77 if not failures else 1
            result = subprocess.run(command, cwd=work, env=environment, capture_output=True,
                                    text=True, timeout=900, check=False)
            print(result.stdout.strip())
            if result.returncode != 0:
                failures.append(f"packaged run exited {result.returncode}: {result.stderr.strip()}")
            if "victory=1" not in result.stdout:
                failures.append("packaged run did not reach victory")
            if any(work.iterdir()):
                failures.append("packaged run wrote files into the working directory")
    for failure in failures:
        print("FAIL:", failure, file=sys.stderr)
    if not failures:
        print("package verification passed")
    return 1 if failures else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--build-dir", required=True, type=pathlib.Path)
    parser.add_argument("--out", type=pathlib.Path, default=ROOT / "build" / "package")
    parser.add_argument("--verify", action="store_true")
    parser.add_argument("--runtime", choices=("build", "static", "system"), default="build",
                        help="C++ runtime linkage to package and verify (default: the build's "
                             "ENGINE_STATIC_CXX_RUNTIME setting)")
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    archive, name = stage(args.build_dir.resolve(), args.out.resolve(), args.runtime)
    if args.verify:
        sys.exit(verify(archive, name))


if __name__ == "__main__":
    main()
