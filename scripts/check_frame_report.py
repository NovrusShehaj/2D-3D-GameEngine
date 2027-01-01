#!/usr/bin/env python3
"""Validate a Platformer2D --perf-report file against its schema.

The C++ writer is only exercised by the CI frame-time step, which runs the
sample but never looks at the JSON it produced. A writer that silently dropped
a field, printed a bad decimal separator or emitted invalid JSON would pass that
step. This check parses the file and asserts the A10 contract, so the sample's
report is covered by a test instead of by a human reading the artifact.

Usage:
  python3 scripts/check_frame_report.py build/evidence/platformer-perf.json
  python3 scripts/check_frame_report.py --self-test   # validate the fixtures
"""

import argparse
import json
import math
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]

# The record the sample writes. Field names here are the A10 contract: a change
# to the C++ writer must change this list too.
REQUIRED_TOP_LEVEL = (
    "schema", "sample", "gate_item", "generated_utc", "frames", "rendered_frames",
    "frame_interval_ms", "frame_cpu_ms", "budget_ms", "budget_met_at_p99", "vsync",
    "frame_limiter_fps", "requested_size", "framebuffer_size", "framebuffer_size_first",
    "framebuffer_size_min", "framebuffer_size_max", "resolution_matches_request",
    "resized_during_run", "renderer", "machine", "outcome", "note",
)
REQUIRED_INTERVALS = ("p50", "p95", "p99", "max")
REQUIRED_SIZE = ("width", "height")
REQUIRED_MACHINE = ("os", "kernel", "arch", "cpu")


class ReportError(Exception):
    """A report that does not satisfy the A10 contract."""


def _require(condition, message):
    if not condition:
        raise ReportError(message)


def _finite_nonnegative(value):
    if not isinstance(value, (int, float)) or isinstance(value, bool):
        return False
    try:
        return math.isfinite(value) and value >= 0
    except OverflowError:
        return False


def _check_size(report, key):
    size = report[key]
    _require(isinstance(size, dict), f"{key} must be an object")
    for field in REQUIRED_SIZE:
        _require(field in size, f"{key} is missing '{field}'")
        value = size[field]
        _require(isinstance(value, int) and not isinstance(value, bool),
                 f"{key}.{field} must be an integer")
        _require(value > 0, f"{key}.{field} must be positive, got {value}")


def validate(report, *, sample="Platformer2D", gate="A10",
             schema="gameengine.frame_time_report.v2"):
    """Validate the frame contract; defaults preserve A10 behavior."""
    _require(isinstance(report, dict), "the report must be a JSON object")
    for key in REQUIRED_TOP_LEVEL:
        _require(key in report, f"missing top-level field '{key}'")

    _require(isinstance(report["schema"], str) and
             report["schema"] == schema,
             f"unexpected schema '{report['schema']}'")
    _require(report["sample"] == sample,
             f"unexpected sample '{report['sample']}'")
    _require(report["gate_item"] == gate,
             f"unexpected gate_item '{report['gate_item']}'")

    intervals = report["frame_interval_ms"]
    _require(isinstance(intervals, dict), "frame_interval_ms must be an object")
    for field in REQUIRED_INTERVALS:
        _require(field in intervals, f"frame_interval_ms is missing '{field}'")
        value = intervals[field]
        _require(_finite_nonnegative(value),
                 f"frame_interval_ms.{field} must be a finite non-negative number")
    # A percentile set that is out of order means the writer is broken.
    _require(intervals["p50"] <= intervals["p95"] <= intervals["p99"] <= intervals["max"],
             "frame_interval_ms percentiles are not monotonically non-decreasing")

    cpu = report["frame_cpu_ms"]
    _require(isinstance(cpu, dict), "frame_cpu_ms must be an object")
    for field in ("p50", "p99"):
        _require(field in cpu, f"frame_cpu_ms is missing '{field}'")
        _require(_finite_nonnegative(cpu[field]),
                 f"frame_cpu_ms.{field} must be a finite non-negative number")
    _require(cpu["p50"] <= cpu["p99"], "frame_cpu_ms percentiles are out of order")
    _require(report["budget_ms"] == 16.6, "A10 budget_ms must be 16.6")
    _require(isinstance(report["budget_met_at_p99"], bool),
             "budget_met_at_p99 must be a boolean")
    _require(_finite_nonnegative(report["frame_limiter_fps"]),
             "frame_limiter_fps must be a finite non-negative number")

    _require(isinstance(report["frames"], int) and
             not isinstance(report["frames"], bool) and report["frames"] >= 0,
             "frames must be a non-negative integer")
    _require(isinstance(report["rendered_frames"], int) and
             not isinstance(report["rendered_frames"], bool) and report["rendered_frames"] >= 0,
             "rendered_frames must be a non-negative integer")
    # frames is the interval sample count, which excludes the first frame's
    # interval; rendered_frames includes it.
    _require(report["frames"] <= report["rendered_frames"],
             "frames cannot exceed rendered_frames")

    _require(isinstance(report["vsync"], bool), "vsync must be a boolean")
    # A10 is specified with vsync off.
    _require(report["vsync"] is False, "vsync must be false for an A10 measurement")

    for key in ("requested_size", "framebuffer_size", "framebuffer_size_first",
                "framebuffer_size_min", "framebuffer_size_max"):
        _check_size(report, key)

    _require(isinstance(report["resolution_matches_request"], bool),
             "resolution_matches_request must be a boolean")
    _require(isinstance(report["resized_during_run"], bool),
             "resized_during_run must be a boolean")

    machine = report["machine"]
    _require(isinstance(machine, dict), "machine must be an object")
    for field in REQUIRED_MACHINE:
        _require(field in machine, f"machine is missing '{field}'")
        _require(isinstance(machine[field], str), f"machine.{field} must be a string")

    _require(isinstance(report["renderer"], str) and report["renderer"],
             "renderer must be a non-empty string")

    outcome = report["outcome"]
    _require(isinstance(outcome, dict), "outcome must be an object")
    _require("victory" in outcome, "outcome is missing 'victory'")
    _require(isinstance(outcome["victory"], bool), "outcome.victory must be a boolean")
    _require("hash" in outcome, "outcome is missing 'hash'")

    # The resolution verdict must agree with the sizes it summarises.
    requested = report["requested_size"]
    actual = report["framebuffer_size"]
    matches = (requested["width"], requested["height"]) == (actual["width"], actual["height"])
    _require(report["resolution_matches_request"] is matches,
             "resolution_matches_request disagrees with the sizes it summarises")
    return report


def validate_file(path, *, validator=validate):
    path = pathlib.Path(path)
    if not path.is_file():
        raise ReportError(f"no report at {path}")
    try:
        report = json.loads(path.read_text(encoding="utf-8"))
    except json.JSONDecodeError as error:
        raise ReportError(f"{path} is not valid JSON: {error}")
    try:
        return validator(report)
    except ReportError as error:
        raise ReportError(f"{path}: {error}")


def self_test():
    """Negative controls: every rejection must fire on a broken report."""
    import copy

    good = {
        "schema": "gameengine.frame_time_report.v2",
        "sample": "Platformer2D",
        "gate_item": "A10",
        "generated_utc": "2026-12-31T00:00:00Z",
        "frames": 999,
        "rendered_frames": 1000,
        "frame_interval_ms": {"p50": 4.0, "p95": 8.0, "p99": 9.0, "max": 20.0},
        "frame_cpu_ms": {"p50": 0.5, "p99": 1.0},
        "budget_ms": 16.6,
        "budget_met_at_p99": True,
        "vsync": False,
        "frame_limiter_fps": 0,
        "requested_size": {"width": 1920, "height": 1080},
        "framebuffer_size": {"width": 1920, "height": 1080},
        "framebuffer_size_first": {"width": 1920, "height": 1080},
        "framebuffer_size_min": {"width": 1920, "height": 1080},
        "framebuffer_size_max": {"width": 1920, "height": 1080},
        "resolution_matches_request": True,
        "resized_during_run": False,
        "renderer": "llvmpipe (LLVM 20.1.2)",
        "machine": {"os": "Linux", "kernel": "Linux 6.1", "arch": "x86_64", "cpu": "test"},
        "outcome": {"victory": True, "hash": "97471a34fb57eaac"},
        "note": "local capture",
    }
    validate(good)

    cases = {
        "vsync on": lambda r: r.__setitem__("vsync", True),
        "missing renderer": lambda r: r.pop("renderer"),
        "missing percentiles": lambda r: r.pop("frame_interval_ms"),
        "unordered percentiles": lambda r: r["frame_interval_ms"].__setitem__("p99", 1.0),
        "negative interval": lambda r: r["frame_interval_ms"].__setitem__("p50", -1.0),
        "frames exceed rendered": lambda r: r.__setitem__("frames", 1001),
        "zero-width framebuffer": lambda r: r["framebuffer_size"].__setitem__("width", 0),
        "float size": lambda r: r["framebuffer_size"].__setitem__("width", 1920.5),
        "resolution verdict disagrees": lambda r: r.__setitem__(
            "framebuffer_size", {"width": 1920, "height": 1048}
        ),
        "wrong gate item": lambda r: r.__setitem__("gate_item", "B7"),
        "wrong sample": lambda r: r.__setitem__("sample", "Scene3D"),
        "empty renderer": lambda r: r.__setitem__("renderer", ""),
        "machine not an object": lambda r: r.__setitem__("machine", "Linux"),
        "wrong schema": lambda r: r.__setitem__("schema", "gameengine.frame_time_report.v1"),
        "non-string schema": lambda r: r.__setitem__("schema", 2),
        "non-finite interval": lambda r: r["frame_interval_ms"].__setitem__("max", math.inf),
        "non-finite CPU": lambda r: r["frame_cpu_ms"].__setitem__("p99", math.nan),
        "missing real budget": lambda r: r.__setitem__("budget_ms", "16.6"),
        "boolean frames": lambda r: r.__setitem__("frames", True),
    }
    failures = []
    for name, mutate in cases.items():
        broken = copy.deepcopy(good)
        mutate(broken)
        try:
            validate(broken)
        except ReportError:
            continue
        failures.append(name)
    if failures:
        raise ReportError(f"these broken reports were accepted: {', '.join(failures)}")
    print(f"frame report self-test: {len(cases)} negative controls rejected, fixture accepted")
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("report", nargs="?", help="path to a --perf-report JSON file")
    parser.add_argument("--self-test", action="store_true",
                        help="run the negative controls instead of reading a file")
    args = parser.parse_args()

    try:
        if args.self_test:
            return self_test()
        if not args.report:
            raise ReportError("pass a report path or --self-test")
        report = validate_file(args.report)
        interval = report["frame_interval_ms"]
        print(
            f"{args.report}: valid A10 report, {report['frames']} intervals, "
            f"p99={interval['p99']:.3f}ms, "
            f"{report['framebuffer_size']['width']}x{report['framebuffer_size']['height']}, "
            f"resolution_matches_request={report['resolution_matches_request']}"
        )
        return 0
    except ReportError as error:
        print(f"FAIL: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
