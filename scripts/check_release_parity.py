#!/usr/bin/env python3
"""Compare two clean builds of one committed source tree; no release or install to system.

Default mode rebuilds, installs, relocates and consumes the Simulation SDK.
--sample additionally enables the desktop configuration and compares the staged
sample archives; --replay demands actual bundled replay on this native host.
A fresh work directory is mandatory. No pass means no release evidence.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tarfile

ROOT = Path(__file__).resolve().parents[1]
TARGETS = {"platformer": "Platformer2D", "scene3d": "Scene3D", "openworld": "OpenWorld"}


def run(command, *, capture=False):
    print("+", subprocess.list2cmdline([str(arg) for arg in command]), flush=True)
    return subprocess.run([str(arg) for arg in command], check=True, text=True,
                          capture_output=capture, timeout=3600)


def sha256(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def inventory(root):
    """Sorted per-file evidence; reject links rather than silently following them."""
    files = {}
    for path in sorted(root.rglob("*")):
        if path.is_symlink():
            raise ValueError(f"unexpected symbolic link: {path.relative_to(root)}")
        if path.is_file():
            files[path.relative_to(root).as_posix()] = {
                "sha256": sha256(path), "size": path.stat().st_size,
            }
    if not files:
        raise ValueError(f"empty inventory: {root}")
    return files


def compare(left, right):
    return {"missing_in_second": sorted(left.keys() - right.keys()),
            "extra_in_second": sorted(right.keys() - left.keys()),
            "changed": sorted(key for key in left.keys() & right.keys()
                              if left[key] != right[key])}


def snapshot(commit, source, archive):
    source.mkdir()
    run(["git", "-C", ROOT, "archive", "--format=tar", "--output", archive, commit])
    with tarfile.open(archive) as stream:
        stream.extractall(source, filter="data")
    archive.unlink()


def build_once(args, commit, work):
    work.mkdir()
    source, build = work / "clean source", work / "clean build"
    snapshot(commit, source, work / "source.tar")
    configure = ["cmake", "-S", source, "-B", build, *args.cmake_arg,
                 "-DCMAKE_BUILD_TYPE=Release", "-DBUILD_SHARED_LIBS=OFF",
                 "-DENGINE_BUILD_DEVUI=OFF", "-DENGINE_BUILD_TESTS=OFF",
                 "-DENGINE_ENABLE_INSTALL=ON",
                 f"-DENGINE_BUILD_DESKTOP={'ON' if args.sample else 'OFF'}",
                 f"-DENGINE_BUILD_SANDBOX={'ON' if args.sample else 'OFF'}"]
    if args.generator:
        configure += ["-G", args.generator]
    if args.architecture:
        configure += ["-A", args.architecture]
    run(configure)
    # All targets needed for an installed SDK must be built, including the
    # desktop AssetCooker if enabled; use the same explicit parallel limit.
    run(["cmake", "--build", build, "--config", "Release", "--parallel", "2"])
    relocated = work / "foreign consumer workspace"
    command = [sys.executable, source / "scripts/check_sdk_relocation.py",
               "--build-dir", build, "--work", relocated, "--config", "Release"]
    if args.generator:
        command += ["--generator", args.generator]
    if args.architecture:
        command += ["--architecture", args.architecture]
    if args.sample:
        command += ["--desktop", *[f"--desktop-cmake-arg={arg}" for arg in args.cmake_arg]]
    run(command)
    sdk = inventory(relocated / "relocated SDK")
    result = {"sdk": sdk, "relocated_consumer_passed": True}
    if args.sample:
        package = work / "sample package"
        run([sys.executable, source / "scripts/package_sample.py", "--sample", args.sample,
             "--build-dir", build, "--out", package,
             "--verify" if args.replay else "--verify-structure"])
        archives = [p for p in package.iterdir() if p.name.endswith((".zip", ".tar.gz"))]
        stages = [p for p in package.iterdir() if p.is_dir()]
        if len(archives) != 1 or len(stages) != 1:
            raise ValueError("expected exactly one package and staging tree")
        result.update(package=inventory(stages[0]), archive_sha256=sha256(archives[0]),
                      native_replay_passed=args.replay)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", required=True, type=Path, help="new directory outside checkout")
    parser.add_argument("--commit", default="HEAD", help="source revision to build twice")
    parser.add_argument("--sample", choices=TARGETS)
    parser.add_argument("--replay", action="store_true", help="require actual packaged replay")
    parser.add_argument("--generator")
    parser.add_argument("--architecture")
    parser.add_argument("--cmake-arg", action="append", default=[], help="local dependency/toolchain option")
    args = parser.parse_args()
    if args.replay and not args.sample:
        parser.error("--replay requires --sample")
    work = args.work.resolve()
    if work == ROOT or ROOT in work.parents:
        parser.error("--work must be outside the source checkout")
    commit = run(["git", "-C", ROOT, "rev-parse", "--verify", f"{args.commit}^{{commit}}"],
                 capture=True).stdout.strip()
    work.mkdir(parents=True, exist_ok=False)
    left = build_once(args, commit, work / "first build")
    right = build_once(args, commit, work / "second build")
    sdk_diff = compare(left["sdk"], right["sdk"])
    result = {"schema": "gameengine.release-parity.v1", "source_commit": commit,
              "sample": args.sample, "first": left, "second": right, "sdk_diff": sdk_diff,
              "independent_rebuilds": True, "release_gate_passed": False}
    equal = not any(sdk_diff.values())
    if args.sample:
        package_diff = compare(left["package"], right["package"])
        bytes_equal = left["archive_sha256"] == right["archive_sha256"]
        result.update(package_diff=package_diff, archive_bytes_equal=bytes_equal)
        equal = equal and not any(package_diff.values()) and bytes_equal
    result["parity_equal"] = equal
    # A new workspace prevents a previous run's summary surviving a failure.
    (work / "parity.json").write_text(json.dumps(result, indent=2, sort_keys=True) + "\n",
                                      encoding="utf-8")
    print(f"Independent build parity: {'PASS' if equal else 'FAIL'}; release gate remains open")
    return 0 if equal else 1


if __name__ == "__main__":
    sys.exit(main())
