#!/usr/bin/env python3
"""Publish and gate the actual results of a CI test run (ENG-P0-006).

Reads CTest JUnit files (ctest --output-junit) and writes one evidence record
per job: the job label, commit SHA, build configuration from CMakeCache.txt,
host, and the real counts of passed, failed, skipped and total tests, plus the
names of any skipped or failed tests. The record is appended to the GitHub job
summary when $GITHUB_STEP_SUMMARY is set and saved as JSON next to the build.

Gates (nonzero exit, with the reason printed):
  * any failed test;
  * fewer than --min-tests tests (a filter that selects nothing is a failure);
  * --no-skips: any skipped test (required graphics must really run);
  * --sanitizer-logs DIR: any non-empty ASan/UBSan/LSan/TSan log file in DIR.

Usage:
  python3 scripts/ci_summary.py --label linux-debug --build-dir build/debug \
      --junit build/evidence/linux-debug.xml --min-tests 6 [--no-skips] \
      [--sanitizer-logs build/sanitizer-logs] [--json build/evidence/linux-debug.json]
"""
import argparse
import json
import os
import pathlib
import platform
import subprocess
import sys
import xml.etree.ElementTree as ElementTree

CACHE_KEYS = ("CMAKE_BUILD_TYPE", "CMAKE_CXX_COMPILER", "CMAKE_CXX_COMPILER_ID",
              "CMAKE_CXX_COMPILER_VERSION", "CMAKE_GENERATOR", "ENGINE_ENABLE_SANITIZERS",
              "ENGINE_ENABLE_TSAN", "ENGINE_WARNINGS_AS_ERRORS", "ENGINE_STATIC_CXX_RUNTIME",
              "ENGINE_BUILD_BENCHMARKS")


def commit_sha():
    # On pull_request events GITHUB_SHA is the synthetic merge commit, not the
    # PR head. EVIDENCE_HEAD_SHA is set by the workflow from
    # github.event.pull_request.head.sha (falling back to github.sha); the
    # checkout commit is recorded separately as checkout_sha.
    for key in ("EVIDENCE_HEAD_SHA", "GITHUB_HEAD_SHA", "GITHUB_SHA"):
        sha = os.environ.get(key)
        if sha:
            return sha
    try:
        return subprocess.run(["git", "rev-parse", "HEAD"], capture_output=True, text=True,
                              check=True).stdout.strip()
    except (OSError, subprocess.CalledProcessError):
        return "unknown"


def checkout_sha():
    return os.environ.get("GITHUB_SHA") or commit_sha()


def configuration(build_dir):
    config = {}
    cache = pathlib.Path(build_dir) / "CMakeCache.txt"
    if cache.is_file():
        for line in cache.read_text(errors="replace").splitlines():
            if ":" not in line or "=" not in line or line.startswith(("//", "#")):
                continue
            key = line.split(":", 1)[0]
            if key in CACHE_KEYS:
                config[key] = line.split("=", 1)[1]
    # Compiler version is not cached by every generator; ask the compiler.
    compiler = config.get("CMAKE_CXX_COMPILER")
    if compiler and "CMAKE_CXX_COMPILER_VERSION" not in config:
        try:
            first = subprocess.run([compiler, "--version"], capture_output=True, text=True,
                                   check=False).stdout.splitlines()
            config["compiler --version"] = first[0] if first else "unknown"
        except OSError:
            pass
    return config


def read_junit(paths):
    tests = []
    problems = []
    for raw in paths:
        path = pathlib.Path(raw)
        if not path.is_file():
            problems.append(f"JUnit report missing: {raw}")
            continue
        try:
            root = ElementTree.parse(path).getroot()
        except (OSError, ElementTree.ParseError) as error:
            problems.append(f"JUnit report unreadable: {raw}: {error}")
            continue
        for case in root.iter("testcase"):
            if case.find("failure") is not None or case.get("status") == "fail":
                outcome = "failed"
            elif case.find("skipped") is not None or case.get("status") == "notrun":
                outcome = "skipped"
            else:
                outcome = "passed"
            tests.append({"name": case.get("name"), "outcome": outcome,
                          "seconds": float(case.get("time") or 0.0)})
    return tests, problems


def sanitizer_findings(directory):
    found = []
    root = pathlib.Path(directory)
    if not root.is_dir():
        return found
    for log in sorted(root.rglob("*")):
        if log.is_file() and log.stat().st_size > 0:
            found.append(str(log))
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--label", required=True)
    parser.add_argument("--build-dir", required=True)
    parser.add_argument("--junit", action="append", required=True)
    parser.add_argument("--min-tests", type=int, default=1)
    parser.add_argument("--no-skips", action="store_true")
    parser.add_argument("--sanitizer-logs")
    parser.add_argument("--json")
    args = parser.parse_args()

    tests, junit_problems = read_junit(args.junit)
    counts = {outcome: sum(1 for t in tests if t["outcome"] == outcome)
              for outcome in ("passed", "failed", "skipped")}
    counts["total"] = len(tests)
    findings = sanitizer_findings(args.sanitizer_logs) if args.sanitizer_logs else []
    record = {
        "label": args.label,
        "sha": commit_sha(),
        "checkout_sha": checkout_sha(),
        "host": f"{platform.system()} {platform.release()} {platform.machine()}",
        "runner": os.environ.get("RUNNER_NAME", "local"),
        "configuration": configuration(args.build_dir),
        "counts": counts,
        "skipped": [t["name"] for t in tests if t["outcome"] == "skipped"],
        "failed": [t["name"] for t in tests if t["outcome"] == "failed"],
        "sanitizer_logs": findings,
    }

    problems = list(junit_problems)
    if counts["failed"]:
        problems.append(f"{counts['failed']} failed: {', '.join(record['failed'])}")
    if counts["total"] < args.min_tests and not junit_problems:
        problems.append(f"only {counts['total']} tests ran (expected at least {args.min_tests})")
    if args.no_skips and counts["skipped"]:
        problems.append(f"{counts['skipped']} required tests were skipped: "
                        f"{', '.join(record['skipped'])}")
    if findings:
        problems.append(f"sanitizer reports: {', '.join(findings)}")
    record["result"] = "fail" if problems else "pass"
    record["problems"] = problems

    commit_line = f"- commit `{record['sha']}`"
    if record["checkout_sha"] != record["sha"]:
        commit_line += f" (checkout `{record['checkout_sha']}`)"
    commit_line += f" on {record['host']} ({record['runner']})"
    lines = [f"### {args.label}: {record['result']}", "", commit_line,
             f"- tests: {counts['passed']} passed, {counts['failed']} failed, "
             f"{counts['skipped']} skipped, {counts['total']} total"]
    for key, value in sorted(record["configuration"].items()):
        lines.append(f"- `{key}` = `{value}`")
    for problem in problems:
        lines.append(f"- **{problem}**")
    text = "\n".join(lines) + "\n"
    print(text)
    summary = os.environ.get("GITHUB_STEP_SUMMARY")
    if summary:
        with open(summary, "a", encoding="utf-8") as output:
            output.write(text + "\n")
    if args.json:
        pathlib.Path(args.json).parent.mkdir(parents=True, exist_ok=True)
        pathlib.Path(args.json).write_text(json.dumps(record, indent=2) + "\n")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
