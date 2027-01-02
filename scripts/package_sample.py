#!/usr/bin/env python3
"""Package and verify a sample: Lumen Leap (2D), Lantern Yard (3D) or OpenWorld (sandbox).

Layout of the package (relative asset root, no installer):
  <Package>-<version>-<platform>/
    <Executable>[.exe]          the game (engine linked statically)
    lib/                        bundled non-system shared libraries, if any (Linux)
    *.dll                       bundled non-system DLLs beside the exe (Windows)
    assets/<content>/...        content and the bundled demo recording
    LICENSE, THIRD_PARTY.md, README.txt
    licenses/                   third-party notices for code compiled into the binary
    PACKAGE-BOM.json            file inventory (SHA-256 and byte count)
    MANIFEST.sha256             all package file hashes, including the BOM

The executable finds its content at <exe>/assets (AssetManager::ResolveRoot), so
the folder runs from any working directory.

Usage:
  python3 scripts/package_sample.py --sample scene3d --build-dir build/release [--out DIR]
  python3 scripts/package_sample.py --sample platformer --build-dir build/release --verify

--verify extracts the archive into a fresh temporary directory, checks that no
development files and no Dear ImGui code are present (P19 shipping rule; the
package must come from a build without ENGINE_BUILD_DEVUI), checks shared-library
resolution (Linux: ldd; Windows: PE imports), checks the required licences and
notices, and runs the bundled demo to victory from an unrelated working
directory with --check-resources. It exits nonzero on any failure; with no
display the run step is reported as SKIPPED (exit 77), never as a pass.
--verify-structure runs the same archive/layout/manifest/notice/library checks
without launching the game (for hosts without the target OpenGL driver).
"""
import argparse
import hashlib
import json
import os
import pathlib
import platform
import re
import shutil
import struct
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


# Windows OS components and the MSVC/UCRT runtime shipped with Windows or the
# Visual C++ Redistributable. Debug CRT DLLs (names ending in D) are not system
# components and must be bundled if a Debug package is ever verified.
WINDOWS_SYSTEM_DLLS = re.compile(
    r"^(api-ms-win-[^\\/]*|ext-ms-win-[^\\/]*|"
    r"(kernel32|kernelbase|user32|gdi32|imm32|winmm|ole32|oleaut32|advapi32|shell32|"
    r"shlwapi|rpcrt4|bcrypt|ws2_32|mswsock|opengl32|glu32|ucrtbase|msvcrt|ntdll|"
    r"secur32|iphlpapi|userenv|winhttp|wininet|psapi|dbghelp|version|dwmapi|uxtheme|"
    r"comdlg32|crypt32|setupapi|cfgmgr32|dxgi|d3d11|d3d9|comctl32|msimg32|winspool|"
    r"wsock32|netapi32|wtsapi32|shcore|propsys|wintrust|normaliz|usp10|dwrite|d2d1|"
    r"windowscodecs|urlmon|oleacc|uiautomationcore|msvcp140|msvcp140_1|msvcp140_2|"
    r"vcruntime140|vcruntime140_1|concrt140|vcomp140)(?:_\d+)?\.dll)$",
    re.IGNORECASE,
)
NOTICE_FILES = ("GLFW.txt", "Khronos.txt", "stb_vorbis.txt")
DEVELOPMENT_PATTERNS = (".cpp", ".hpp", ".h", ".c", ".py", ".cmake", "CMakeLists.txt", ".o",
                        ".a", ".pdb", ".lib")

SAMPLES = {
    "platformer": {
        "package": "LumenLeap",
        "executable": "Platformer2D",
        "assets": ROOT / "samples" / "Platformer2D" / "assets",
        "libraries": ("glad", "stb", "picojson", "font8x8", "miniaudio"),
        "required": ("assets/platformer/demo.rec", "assets/platformer/levels/level1.json",
                     "assets/platformer/levels/level2.json", "assets/platformer/music.ogg"),
        "readme": (
            "Lumen Leap - GameEngine 2D vertical slice\n\n"
            "Run ./{exe} from this folder or any other directory; content is read\n"
            "from the assets/ folder next to the executable.\n\n"
            "Controls: arrows/A-D move, Space/Z/Up jump, Down/S drop through planks,\n"
            "Esc/P pause, Enter confirm. Gamepad: stick/d-pad, A jump, Start pause, B back.\n"
            "Options: ./{exe} --help   (for example --demo plays the bundled replay)\n\n"
            "Saves and key bindings are stored in the per-user data directory\n"
            "(Linux: ~/.local/share/LumenLeap, macOS: ~/Library/Application Support/LumenLeap,\n"
            "Windows: %APPDATA%\\LumenLeap).\n\n"),
    },
    "scene3d": {
        "package": "LanternYard",
        "executable": "Scene3D",
        "assets": ROOT / "samples" / "Scene3D" / "assets",
        "libraries": ("glad", "stb", "picojson", "font8x8", "miniaudio", "cgltf", "jolt"),
        "required": ("assets/scene3d/demo.rec", "assets/scene3d/level.scene.json",
                     "assets/scene3d/models/humanoid.gltf", "assets/scene3d/audio/wind.wav"),
        "readme": (
            "Lantern Yard - GameEngine 3D vertical slice\n\n"
            "Run ./{exe} from this folder or any other directory; content is read\n"
            "from the assets/ folder next to the executable.\n\n"
            "Light the three lanterns, then reach the exit. Controls: WASD/arrows move,\n"
            "Shift run, Space jump, Q/E turn the camera, Esc/P pause, Enter confirm.\n"
            "Gamepad: left stick move, right stick turn, A jump, RB run, Start pause.\n"
            "Options: ./{exe} --help   (for example --demo plays the bundled replay)\n\n"
            "Saves are stored in the per-user data directory (Linux:\n"
            "~/.local/share/LanternYard, macOS: ~/Library/Application Support/LanternYard,\n"
            "Windows: %APPDATA%\\LanternYard).\n\n"),
    },
    "openworld": {
        "package": "OpenWorld",
        "executable": "OpenWorld",
        "assets": ROOT / "samples" / "OpenWorld" / "assets",
        "libraries": ("glad", "stb", "picojson", "font8x8", "miniaudio", "cgltf", "jolt",
                      "recastnavigation"),
        "required": ("assets/openworld/models/walker.gltf", "assets/openworld/audio/engine.wav",
                     "openworld-128.pack"),
        # The 4.1 km world is cooked by the packaged binary itself.
        "cook": ["--cook", "{target}/openworld-128.pack", "--size", "128"],
        # Strict streaming budgets are covered by StreamingPolicyTests and the
        # local sandbox gate; shared software-renderer CI runners can block for
        # milliseconds in the driver, so the package smoke checks resources only.
        "verify_args": ["--skip-without-display", "--demo", "--frames", "1800",
                        "--render", "640", "360", "--check-resources", "--null-audio",
                        "--uncapped"],
        "verify_marker": "shutdown sandbox_clean=1 GPU=0 assets=0 voices=0",
        "readme": (
            "OpenWorld - GameEngine sandbox prototype\n\n"
            "Run ./{exe} from this folder or any other directory; content is read\n"
            "from assets/ and openworld-128.pack next to the executable.\n\n"
            "Walk the town, take the car (E near the driver door), follow the highways\n"
            "to the edges of the 4.1 km map. Controls: WASD move/drive, Shift run,\n"
            "Space jump/handbrake, E enter/exit, Q/R turn the camera, Esc quit.\n"
            "Options: ./{exe} --help   (for example --demo runs the autopilot traversal)\n\n"),
    },
}


def version():
    text = (ROOT / "CMakeLists.txt").read_text()
    match = re.search(r"project\(GameEngine VERSION ([0-9.]+)", text)
    return match.group(1) if match else "0.0.0"


def platform_tag():
    system = platform.system().lower()
    machine = platform.machine().lower().replace("amd64", "x86_64")
    names = {"linux": "linux", "windows": "windows", "darwin": "macos"}
    return f"{names.get(system, system)}-{machine}"


def executable(sample, build_dir):
    base = sample["executable"]
    for name in (base, base + ".exe"):
        for candidate in (build_dir / name, build_dir / "Release" / name):
            if candidate.is_file():
                return candidate
    raise SystemExit(f"{base} not found in {build_dir}; build the release preset first")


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


def is_windows_system_dll(name):
    return bool(WINDOWS_SYSTEM_DLLS.match(name))


def pe_dependencies(binary):
    """Imported DLL names from a PE32/PE32+ executable (Windows packages)."""
    data = pathlib.Path(binary).read_bytes()
    if len(data) < 0x40 or data[:2] != b"MZ":
        return []
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    if pe + 24 > len(data) or data[pe:pe + 4] != b"PE\0\0":
        return []
    coff = pe + 4
    sections_count = struct.unpack_from("<H", data, coff + 2)[0]
    optional_size = struct.unpack_from("<H", data, coff + 16)[0]
    optional = coff + 20
    if optional + optional_size > len(data):
        return []
    magic = struct.unpack_from("<H", data, optional)[0]
    if magic == 0x20B:
        directory = optional + 112
    elif magic == 0x10B:
        directory = optional + 96
    else:
        return []
    import_rva, import_size = struct.unpack_from("<II", data, directory + 8)
    if import_rva == 0 or import_size == 0:
        return []
    sections = []
    section_table = optional + optional_size
    for i in range(sections_count):
        offset = section_table + i * 40
        if offset + 40 > len(data):
            return []
        virtual_size, virtual_address, raw_size, raw_offset = struct.unpack_from("<IIII", data, offset + 8)
        sections.append((virtual_address, max(virtual_size, raw_size), raw_offset))

    def to_offset(rva):
        for address, span, raw in sections:
            if address <= rva < address + span:
                return raw + (rva - address)
        return None

    table = to_offset(import_rva)
    names = []
    while table is not None and table + 20 <= len(data):
        name_rva = struct.unpack_from("<I", data, table + 12)[0]
        if name_rva == 0:
            break
        name_offset = to_offset(name_rva)
        if name_offset is None or name_offset >= len(data):
            break
        terminator = data.find(b"\0", name_offset)
        if terminator < 0:
            break
        names.append(data[name_offset:terminator].decode("ascii", "replace"))
        table += 20
    return sorted(set(names))


def windows_dependencies(binary):
    """Non-system DLLs imported directly or transitively by `binary`."""
    found = []
    seen = set()
    pending = [pathlib.Path(binary)]
    while pending:
        current = pending.pop(0)
        parent = current.parent
        for name in pe_dependencies(current):
            key = name.lower()
            if key in seen or is_windows_system_dll(name):
                continue
            seen.add(key)
            candidate = parent / name
            if not candidate.is_file():
                raise SystemExit(
                    f"{current.name} needs {name}, which was not found beside the executable; "
                    "build a Release package with the runtime DLLs present")
            found.append((name, candidate))
            pending.append(candidate)
    return found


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


# ENG-P9-003 (F17): archives are byte-for-byte reproducible from the same
# staged files. Members are sorted, timestamps are fixed (SOURCE_DATE_EPOCH or
# 2000-01-01), owners are root/0, modes are 0755 for directories and
# executables and 0644 otherwise, and the gzip header carries no name or time.
# MANIFEST.sha256 inside the package lists every file's hash, so two packages
# can be compared file by file.
ARCHIVE_EPOCH = int(os.environ.get("SOURCE_DATE_EPOCH", "946684800"))


def package_files(target):
    return sorted((p for p in target.rglob("*")), key=lambda p: p.relative_to(target).as_posix())


def normalized_mode(path):
    if path.is_dir() or os.access(path, os.X_OK):
        return 0o755
    return 0o644


BOM_NAME = "PACKAGE-BOM.json"
MANIFEST_NAME = "MANIFEST.sha256"


def file_inventory(target, excluded=()):
    entries = {}
    for path in package_files(target):
        relative = path.relative_to(target).as_posix()
        if path.is_symlink():
            raise ValueError(f"unexpected symbolic link in package: {relative}")
        if path.is_file() and relative not in excluded:
            entries[relative] = {
                "sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
                "size": path.stat().st_size,
            }
    return entries


def write_bom(target):
    """Inventory of package files (not a dependency/version SBOM)."""
    bom = target / BOM_NAME
    bom.write_text(json.dumps({"schema": "gameengine.package-bom.v1",
                               "files": file_inventory(target, (BOM_NAME, MANIFEST_NAME))},
                              sort_keys=True, indent=2) + "\n", encoding="utf-8")
    return bom


def write_manifest(target, name):
    manifest = target / MANIFEST_NAME
    lines = []
    for path in package_files(target):
        if path.is_file() and path != manifest:
            digest = hashlib.sha256(path.read_bytes()).hexdigest()
            lines.append(f"{digest}  {name}/{path.relative_to(target).as_posix()}")
    manifest.write_text("\n".join(lines) + "\n")
    return manifest


def write_tar_gz(archive, target, name):
    import gzip
    import io
    buffer = io.BytesIO()
    with tarfile.open(fileobj=buffer, mode="w", format=tarfile.PAX_FORMAT) as output:
        entries = [target] + package_files(target)
        for path in entries:
            relative = path.relative_to(target).as_posix()
            info = output.gettarinfo(str(path),
                                     arcname=name if relative == "." else f"{name}/{relative}")
            info.mtime = ARCHIVE_EPOCH
            info.uid = info.gid = 0
            info.uname = info.gname = ""
            info.mode = normalized_mode(path)
            info.pax_headers = {}
            if path.is_file():
                with open(path, "rb") as data:
                    output.addfile(info, data)
            else:
                output.addfile(info)
    with open(archive, "wb") as raw:
        with gzip.GzipFile(filename="", mode="wb", fileobj=raw, mtime=0, compresslevel=9) as out:
            out.write(buffer.getvalue())


def write_zip(archive, target, name):
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as output:
        for path in package_files(target):
            relative = f"{name}/{path.relative_to(target).as_posix()}"
            if path.is_dir():
                relative += "/"
            info = zipfile.ZipInfo(relative, date_time=(2000, 1, 1, 0, 0, 0))
            info.external_attr = (0o40000 | normalized_mode(path)
                                  if path.is_dir() else 0o100000 | normalized_mode(path)) << 16
            info.compress_type = zipfile.ZIP_DEFLATED
            output.writestr(info, b"" if path.is_dir() else path.read_bytes())


def stage(sample, build_dir, out_dir, runtime_request="build"):
    name = f"{sample['package']}-{version()}-{platform_tag()}"
    target = out_dir / name
    if target.exists():
        shutil.rmtree(target)
    target.mkdir(parents=True)
    binary = executable(sample, build_dir)
    runtime = resolve_runtime(runtime_request, build_dir, binary)
    if runtime == "static":
        runtime_note = "C++ runtime: static (libstdc++/libgcc are linked into the executable).\n"
    elif platform.system() == "Windows":
        runtime_note = ("C++ runtime: system (MSVC runtime; install the Microsoft Visual C++ "
                        "Redistributable if the target machine lacks it).\n")
    else:
        needed = required_glibcxx(binary) if platform.system() == "Linux" else None
        runtime_note = ("C++ runtime: system (the target's libstdc++ is used" +
                        (f"; it must provide {needed} or newer" if needed else "") + ").\n")
    shutil.copy2(binary, target / binary.name)
    if platform.system() == "Linux" and shutil.which("strip"):
        # Jolt's own build adds -g; ship without DWARF but keep the symbol
        # table (check_no_imgui.py inspects it).
        subprocess.run(["strip", "--strip-debug", str(target / binary.name)], check=True)
    shutil.copytree(sample["assets"], target / "assets")
    for document in ("LICENSE", "THIRD_PARTY.md"):
        shutil.copy2(ROOT / document, target / document)
    licenses = target / "licenses"
    licenses.mkdir()
    for library in sample["libraries"]:
        candidates = [ROOT / "third_party" / library / name for name in ("LICENSE", "LICENSE.txt")]
        source = next((c for c in candidates if c.is_file()), None)
        if source is None:
            raise SystemExit(f"missing licence for {library}: {candidates[0]}")
        shutil.copy2(source, licenses / f"{library}-LICENSE")
    # Notices for code linked into the game (GLM is no longer a dependency).
    for notice in NOTICE_FILES:
        source = ROOT / "docs" / "dependency-notices" / notice
        if not source.is_file():
            raise SystemExit(f"missing dependency notice: {source}")
        shutil.copy2(source, licenses / notice)
    bundled = []
    if platform.system() == "Windows":
        # Bundle non-system DLLs (glfw3.dll) before any cook step runs the
        # staged executable, which cannot start without them.
        for library, path in windows_dependencies(binary):
            shutil.copy2(path, target / library)
            bundled.append(library)
        bundled_note = (f"Bundled DLLs: {', '.join(bundled)}\n" if bundled else "")
    if "cook" in sample:
        command = [str(target / binary.name)] + [a.format(target=target) for a in sample["cook"]]
        subprocess.run(command, check=True)
    if platform.system() != "Windows":
        for library, path, missing in ldd(binary):
            if missing:
                raise SystemExit(f"{binary} has an unresolved dependency: {library}")
            if path and not SYSTEM_LIBRARIES.match(library):
                (target / "lib").mkdir(exist_ok=True)
                shutil.copy2(path, target / "lib" / library)
                bundled.append(library)
        bundled_note = (f"Bundled libraries in lib/: {', '.join(bundled)}\n"
                        if bundled else "")
    (target / "README.txt").write_text(
        sample["readme"].format(exe=binary.name) +
        "Licensed under the MIT License (LICENSE). Third-party notices: THIRD_PARTY.md and\n"
        "licenses/.\n" + runtime_note + bundled_note)
    write_bom(target)
    manifest = write_manifest(target, name)
    if platform.system() == "Windows":
        archive = out_dir / f"{name}.zip"
        write_zip(archive, target, name)
    else:
        archive = out_dir / f"{name}.tar.gz"
        write_tar_gz(archive, target, name)
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    (out_dir / f"{archive.name}.sha256").write_text(f"{digest}  {archive.name}\n")
    shutil.copy2(manifest, out_dir / f"{name}.manifest.sha256")
    print(f"packaged {archive} sha256={digest} runtime={runtime} bundled={bundled or 'none'}")
    return archive, name


def has_display():
    if platform.system() != "Linux":
        return True
    return bool(os.environ.get("DISPLAY") or os.environ.get("WAYLAND_DISPLAY"))


def verify(sample, archive, name, run=True):
    failures = []
    with tempfile.TemporaryDirectory(prefix="sample-package-verify-") as temp:
        temp = pathlib.Path(temp)
        if archive.suffix == ".zip":
            with zipfile.ZipFile(archive) as source:
                source.extractall(temp)
        else:
            with tarfile.open(archive) as source:
                source.extractall(temp, filter="data")
        package = temp / name
        if {path.name for path in temp.iterdir()} != {name}:
            failures.append("unexpected top-level package layout")
        base = sample["executable"]
        binary = next((package / n for n in (base, base + ".exe") if (package / n).is_file()),
                      None)
        if binary is None:
            failures.append("executable missing from the package")
        for file in package.rglob("*"):
            if file.is_file() and file.name.endswith(DEVELOPMENT_PATTERNS):
                failures.append(f"development file in package: {file.relative_to(package)}")
        manifest = package / MANIFEST_NAME
        bom = package / BOM_NAME
        try:
            expected = file_inventory(package, (MANIFEST_NAME,))
            if manifest.is_file():
                actual = {}
                for line in manifest.read_text(encoding="utf-8").splitlines():
                    digest, relative = line.split("  ", 1)
                    prefix = name + "/"
                    if not relative.startswith(prefix) or relative[len(prefix):] in actual:
                        raise ValueError("manifest entry outside package or duplicated")
                    actual[relative[len(prefix):]] = digest
                if actual != {path: info["sha256"] for path, info in expected.items()}:
                    failures.append("manifest mismatch: inventory or digest differs")
            if bom.is_file():
                data = json.loads(bom.read_text(encoding="utf-8"))
                if data != {"schema": "gameengine.package-bom.v1",
                            "files": {path: info for path, info in expected.items()
                                      if path != BOM_NAME}}:
                    failures.append("package BOM mismatch")
        except (ValueError, OSError) as error:
            failures.append(f"invalid package inventory: {error}")
        for required in ("LICENSE", "THIRD_PARTY.md", "README.txt", MANIFEST_NAME, BOM_NAME,
                         *sample["required"]):
            if not (package / required).is_file():
                failures.append(f"missing {required}")
        for notice in [f"{library}-LICENSE" for library in sample["libraries"]] + list(NOTICE_FILES):
            if not (package / "licenses" / notice).is_file():
                failures.append(f"missing notice licenses/{notice}")
        if binary is not None and shutil.which("nm"):
            check = subprocess.run([sys.executable, str(ROOT / "scripts" / "check_no_imgui.py"),
                                    str(binary)], capture_output=True, text=True, check=False)
            print(check.stdout.strip())
            if check.returncode != 0:
                failures.append("shipping binary contains developer-UI (ImGui) code")
        if binary is not None:
            if platform.system() == "Windows":
                try:
                    windows_dependencies(binary)
                except SystemExit as error:
                    failures.append(f"missing bundled DLL: {error}")
            for library, path, missing in ldd(binary):
                if missing:
                    failures.append(f"unresolved library {library}")
                elif path and str(ROOT) in path:
                    failures.append(f"library resolved from the source tree: {path}")
        if binary is not None and run and not failures:
            work = temp / "elsewhere"
            work.mkdir()
            environment = {k: v for k, v in os.environ.items() if k != "ENGINE_ASSET_ROOT"}
            environment["XDG_DATA_HOME"] = str(temp / "userdata")
            if platform.system() == "Windows":
                # SaveGame reads APPDATA; keep verification away from real saves.
                environment["APPDATA"] = str(temp / "userdata")
                environment["LOCALAPPDATA"] = str(temp / "userdata")
                environment["USERPROFILE"] = str(temp / "userdata")
                # Do not accidentally resolve development-only vcpkg DLLs on
                # PATH; the packaged DLLs are next to the executable.
                system_root = pathlib.Path(environment.get("SystemRoot", r"C:\Windows"))
                environment["PATH"] = os.pathsep.join((str(system_root / "System32"),
                                                        str(system_root)))
            command = [str(binary)] + sample.get(
                "verify_args", ["--skip-without-display", "--demo", "--exit-on-victory",
                                "--check-resources", "--null-audio", "--uncapped", "--size",
                                "640x360"])
            if not has_display():
                print("SKIPPED: no display for the packaged run")
                return 77 if not failures else 1
            result = subprocess.run(command, cwd=work, env=environment, capture_output=True,
                                    text=True, timeout=900, check=False)
            print(result.stdout.strip())
            if result.returncode == 77:
                print("SKIPPED: packaged executable reported no display")
                return 77 if not failures else 1
            if result.returncode != 0:
                failures.append(f"packaged run exited {result.returncode}: {result.stderr.strip()}")
            marker = sample.get("verify_marker", "victory=1")
            if marker not in result.stdout:
                failures.append(f"packaged run did not report '{marker}'")
            if any(work.iterdir()):
                failures.append("packaged run wrote files into the working directory")
    for failure in failures:
        print("FAIL:", failure, file=sys.stderr)
    if not failures:
        print("package verification passed" if run else "package structure verification passed")
    return 1 if failures else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--sample", choices=sorted(SAMPLES), default="platformer")
    parser.add_argument("--build-dir", required=True, type=pathlib.Path)
    parser.add_argument("--out", type=pathlib.Path, default=ROOT / "build" / "package")
    parser.add_argument("--verify", action="store_true")
    parser.add_argument("--verify-structure", action="store_true",
                        help="unpack and check layout, manifest, notices and bundled libraries "
                             "without launching the game")
    parser.add_argument("--runtime", choices=("build", "static", "system"), default="build",
                        help="C++ runtime linkage to package and verify (default: the build's "
                             "ENGINE_STATIC_CXX_RUNTIME setting)")
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    sample = SAMPLES[args.sample]
    archive, name = stage(sample, args.build_dir.resolve(), args.out.resolve(), args.runtime)
    if args.verify or args.verify_structure:
        sys.exit(verify(sample, archive, name, run=not args.verify_structure))


if __name__ == "__main__":
    main()
