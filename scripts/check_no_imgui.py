#!/usr/bin/env python3
"""P19: prove that shipping binaries contain no Dear ImGui code.

Usage:
  check_no_imgui.py FILE...                 fail if any FILE has an ImGui symbol
  check_no_imgui.py --expect-present FILE   positive control: fail if FILE has none

FILE may be an executable, shared object or static archive. Symbols are read
with `nm --demangle` (defined and undefined, plus the dynamic table for
executables), so a stripped binary is also checked through `strings` for the
ImGui version banner and ImGui-specific identifiers. Exit 0 on success, 1 on a
finding, 2 on usage or tool errors.
"""
import pathlib
import re
import shutil
import subprocess
import sys

# Namespace-qualified C++ symbols and ImGui-only type names.
SYMBOL = re.compile(r"\bImGui::|\bImGui[A-Z]\w*|\bImDrawList\b|\bImFontAtlas\b|\bImGuiContext\b")
# Text that only appears when ImGui code is linked in (version string, ini keys).
STRINGS = (b"Dear ImGui", b"imgui.ini", b"ImGuiContext", b"##Combo_%02d")


def symbols(path):
    found = []
    for extra in ([], ["--dynamic"]):
        result = subprocess.run(["nm", "--demangle", *extra, str(path)],
                                capture_output=True, text=True)
        if result.returncode != 0:
            continue  # --dynamic fails on archives; a stripped binary has no table
        found += [line for line in result.stdout.splitlines() if SYMBOL.search(line)]
    return found


def strings(path):
    data = pathlib.Path(path).read_bytes()
    return [token.decode() for token in STRINGS if token in data]


def main(argv):
    expect = False
    if argv and argv[0] == "--expect-present":
        expect, argv = True, argv[1:]
    if not argv:
        print(__doc__.strip(), file=sys.stderr)
        return 2
    if shutil.which("nm") is None:
        print("check_no_imgui: nm (binutils) is required", file=sys.stderr)
        return 2
    failed = False
    for name in argv:
        path = pathlib.Path(name)
        if not path.is_file():
            print(f"check_no_imgui: missing file {path}", file=sys.stderr)
            return 2
        hits = symbols(path)
        text = strings(path)
        present = bool(hits or text)
        if expect and not present:
            print(f"FAIL {path}: expected ImGui symbols (positive control) but found none")
            failed = True
        elif not expect and present:
            print(f"FAIL {path}: ImGui code found in a shipping artefact")
            for line in hits[:10]:
                print(f"  symbol: {line.strip()}")
            for token in text:
                print(f"  string: {token}")
            failed = True
        else:
            state = "contains ImGui (control)" if expect else "no ImGui symbols"
            print(f"ok   {path}: {state}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
