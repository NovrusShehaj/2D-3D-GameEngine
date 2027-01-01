#!/usr/bin/env python3
"""Validate Scene3D B7 frame evidence (does not qualify Gate B)."""

import argparse
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from check_frame_report import (
    ReportError, _finite_nonnegative, _require, validate, validate_file,
)

SCHEMA = "gameengine.scene3d_frame_time_report.v1"


def count(value):
    return isinstance(value, int) and not isinstance(value, bool) and value >= 0


def validate_scene3d(report):
    validate(report, sample="Scene3D", gate="B7", schema=SCHEMA)
    _require(report["frames"] >= 1 and report["rendered_frames"] == report["frames"] + 1,
             "frame counts must exclude exactly the initialization interval")
    _require(report["budget_met_at_p99"] is
             (report["frame_interval_ms"]["p99"] <= report["budget_ms"]),
             "budget verdict disagrees with p99")
    _require(report.get("reference_machine_named") is False and
             report.get("b7_status") == "not passed", "local capture cannot qualify B7")
    _require(report["renderer"] not in ("unavailable", "unknown"),
             "renderer/driver is unavailable")
    _require(report["frame_limiter_fps"] == 0, "B7 requires uncapped capture")
    for axis in ("width", "height"):
        low, high = report["framebuffer_size_min"][axis], report["framebuffer_size_max"][axis]
        _require(low <= report["framebuffer_size_first"][axis] <= high and
                 low <= report["framebuffer_size"][axis] <= high,
                 "framebuffer size bounds are inconsistent")
    _require(report["resized_during_run"] is
             (report["framebuffer_size_min"] != report["framebuffer_size_max"]),
             "resize verdict disagrees with bounds")
    for field in ("renderer_frames", "gpu_samples", "gpu_missing_frames",
                  "max_gpu_result_lag_frames"):
        _require(count(report.get(field)), f"{field} must be a non-negative integer")
    _require(report["gpu_samples"] <= report["renderer_frames"] <= report["frames"] and
             report["gpu_missing_frames"] == report["renderer_frames"] - report["gpu_samples"],
             "GPU coverage counts are inconsistent")
    _require(report["renderer_frames"] > 0, "no actual renderer frames")
    for field in ("renderer_gpu_ms", "paired_frame_cpu_ms"):
        _require(field in report, f"missing {field}")
        values = report[field]
        if report["gpu_samples"] == 0:
            _require(values is None, f"{field} must be null when no GPU samples arrived")
        else:
            _require(isinstance(values, dict) and
                     all(_finite_nonnegative(values.get(p)) for p in ("p50", "p95", "p99", "max")),
                     f"{field} must contain finite non-negative percentiles")
            _require(values["p50"] <= values["p95"] <= values["p99"] <= values["max"],
                     f"{field} percentiles are unordered")
    lag = report["max_gpu_result_lag_frames"]
    _require((lag == 0 if report["gpu_samples"] == 0 else 0 < lag <= report["rendered_frames"]),
             "GPU latency is inconsistent with coverage")
    _require(isinstance(report["outcome"]["hash"], str) and
             re.fullmatch(r"[0-9a-f]{16}", report["outcome"]["hash"]),
             "outcome hash must be a 64-bit hex string")
    return report


def validate_scene3d_file(path):
    return validate_file(path, validator=validate_scene3d)


def smoke(executable):
    """Run the existing graphics replay in a fresh directory."""
    with tempfile.TemporaryDirectory(prefix="scene3d-report-smoke-") as temp:
        path = Path(temp) / "report.json"
        result = subprocess.run([
            executable, "--skip-without-display", "--demo", "--exit-on-victory",
            "--check-resources", "--null-audio", "--uncapped", "--size", "640x360",
            "--perf-report", str(path),
        ], check=False)
        if result.returncode:
            return result.returncode
        report = validate_scene3d_file(path)
        _require(report["outcome"]["victory"], "graphics replay did not reach victory")
        print("Scene3D replay and fresh B7 schema validated (not a reference measurement)")
        return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("report", nargs="?")
    parser.add_argument("--run-sample", help="smoke-test the actual Scene3D executable")
    args = parser.parse_args()
    try:
        if args.run_sample:
            return smoke(args.run_sample)
        if not args.report:
            parser.error("pass report or --run-sample")
        report = validate_scene3d_file(args.report)
    except (ReportError, OSError, UnicodeError) as error:
        print(f"FAIL: {error}", file=sys.stderr)
        return 1
    print(f"valid B7 report: {report['frames']} intervals, {report['gpu_samples']} GPU pairs; "
          "Gate B remains open")
    return 0


if __name__ == "__main__":
    sys.exit(main())
