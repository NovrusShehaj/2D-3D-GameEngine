#!/usr/bin/env python3
"""Verify that each tutorial quotes its finished program verbatim.

Pairs: docs/tutorial-platformer.md <-> samples/TutorialPlatformer/main.cpp and
docs/tutorial-3d.md <-> samples/Tutorial3D/main.cpp. Every code block preceded by
an HTML comment `<!-- snippet: NAME -->` must equal the region between
`// snippet-begin: NAME` and `// snippet-end` in the sample (after removing common
indentation and trailing whitespace), and every region in the sample must be
quoted by the tutorial. Exit 0 on success, 1 with a diff on drift.
"""
import difflib
import pathlib
import re
import sys
import textwrap

ROOT = pathlib.Path(__file__).resolve().parents[1]
PAIRS = [
    (ROOT / "samples" / "TutorialPlatformer" / "main.cpp", ROOT / "docs" / "tutorial-platformer.md"),
    (ROOT / "samples" / "Tutorial3D" / "main.cpp", ROOT / "docs" / "tutorial-3d.md"),
]


def normalise(text):
    lines = [line.rstrip() for line in textwrap.dedent(text).strip("\n").splitlines()]
    return "\n".join(lines)


def check(source_path, document_path):
    source = source_path.read_text()
    document = document_path.read_text()
    regions = {name: normalise(body) for name, body in
               re.findall(r"// snippet-begin: (\w+)\n(.*?)// snippet-end", source, re.S)}
    quoted = {name: normalise(body) for name, body in
              re.findall(r"<!-- snippet: (\w+) -->\s*```cpp\n(.*?)```", document, re.S)}
    failures = []
    for name in sorted(set(regions) | set(quoted)):
        if name not in quoted:
            failures.append(f"snippet '{name}' is in the sample but not in the tutorial")
        elif name not in regions:
            failures.append(f"snippet '{name}' is quoted by the tutorial but not in the sample")
        elif regions[name] != quoted[name]:
            diff = "\n".join(difflib.unified_diff(regions[name].splitlines(),
                                                  quoted[name].splitlines(),
                                                  "sample", "tutorial", lineterm=""))
            failures.append(f"snippet '{name}' differs:\n{diff}")
    for failure in failures:
        print(f"FAIL {document_path.name}:", failure, file=sys.stderr)
    if failures:
        return 1
    print(f"{document_path.name}: tutorial snippets match ({len(regions)} regions)")
    return 0


def main():
    return 1 if any([check(source, document) for source, document in PAIRS]) else 0


if __name__ == "__main__":
    sys.exit(main())
