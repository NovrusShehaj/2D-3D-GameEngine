#!/usr/bin/env python3
"""Build a candidate source archive from explicit authored roots (no Git mutation)."""

import pathlib
import sys
import tarfile

root = pathlib.Path(__file__).resolve().parents[1]
output = root / "build" / "GameEngine-0.1.0-source.tar.gz"
roots = [
    "CMakeLists.txt",
    "CMakePresets.json",
    "README.md",
    "LICENSE",
    "THIRD_PARTY.md",
    "CHANGELOG.md",
    "CONTRIBUTING.md",
    ".gitignore",
    ".clang-format",
    "include",
    "src",
    "samples",
    "templates",
    "tools",
    "benchmarks",
    "cmake",
    "tests",
    "third_party",
    "scripts",
    "docs",
    ".github",
]

missing = [item for item in roots if not (root / item).exists()]
if missing:
    print(f"source_archive: missing authored roots: {missing}", file=sys.stderr)
    sys.exit(1)

# The output directory is a build artifact and may not exist on a clean tree.
output.parent.mkdir(parents=True, exist_ok=True)

with tarfile.open(output, "w:gz") as archive:
    for item in roots:
        path = root / item
        files = sorted(path.rglob("*")) if path.is_dir() else [path]
        for file in files:
            if not file.is_file():
                continue
            if file.suffix in [".pyc", ".log"] or "__pycache__" in file.parts:
                continue
            archive.add(
                file,
                arcname="GameEngine-0.1.0/" + str(file.relative_to(root)),
                recursive=False,
            )

print(output)
