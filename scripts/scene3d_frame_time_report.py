#!/usr/bin/env python3
"""Capture Lantern Yard's full B7 demo with fresh, validated evidence."""

import argparse
import hashlib
import json
from pathlib import Path
import statistics
import subprocess
import sys

from check_scene3d_frame_report import validate_scene3d_file
from frame_time_report import (
    ROOT, atomic_write_text, capture_output, find_sample, run_once, xvfb_prefix,
)


def digest(path):
    sha = hashlib.sha256()
    with path.open("rb") as source:
        for chunk in iter(lambda: source.read(1024 * 1024), b""):
            sha.update(chunk)
    return sha.hexdigest()


def assets_for(executable, override):
    if override:
        root = Path(override).resolve()
        if (root / "scene3d" / "demo.rec").is_file():
            return root
        raise SystemExit(f"Scene3D demo is missing from {root}")
    for root in (executable.parent / "assets",
                 executable.parent.parent / "share" / "GameEngine" / "assets"):
        if (root / "scene3d" / "demo.rec").is_file():
            return root
    raise SystemExit("Scene3D demo not found beside executable; pass --asset-root")


def fingerprints(executable, root):
    # Identity, not an attestation or a package-integrity verdict.
    for directory in (executable.parent, executable.parent.parent):
        manifest = directory / "MANIFEST.sha256"
        if manifest.is_file():
            break
    else:
        manifest = None
    return {
        "executable_sha256": digest(executable),
        "demo_sha256": digest(root / "scene3d" / "demo.rec"),
        "package_manifest_sha256": digest(manifest) if manifest else None,
    }


def summarise(reports, identity):
    p99s = [report["frame_interval_ms"]["p99"] for report in reports]
    return {
        "schema": "gameengine.scene3d_frame_time_summary.v1",
        "sample": "Scene3D", "gate_item": "B7", "runs": len(reports),
        "frame_interval_ms_p99": {
            "values": p99s, "median": statistics.median(p99s), "worst": max(p99s),
        },
        "frame_cpu_ms_p99": [report["frame_cpu_ms"]["p99"] for report in reports],
        "renderer_gpu_ms_p99": [
            report["renderer_gpu_ms"]["p99"] if report["renderer_gpu_ms"] else None
            for report in reports
        ],
        "paired_frame_cpu_ms_p99": [
            report["paired_frame_cpu_ms"]["p99"] if report["paired_frame_cpu_ms"] else None
            for report in reports
        ],
        "frames": [report["frames"] for report in reports],
        "gpu_samples": [report["gpu_samples"] for report in reports],
        "gpu_missing_frames": [report["gpu_missing_frames"] for report in reports],
        "gpu_breakdown_available_every_run": all(report["gpu_samples"] > 0 for report in reports),
        "budget_ms": 16.6,
        "budget_met_at_p99_every_run": all(p99 <= 16.6 for p99 in p99s),
        "resolution_1920x1080_every_run": all(
            report["requested_size"] == {"width": 1920, "height": 1080} and
            report["resolution_matches_request"] for report in reports
        ),
        "consistent_renderer": all(
            report["renderer"] == reports[0]["renderer"] for report in reports),
        "consistent_machine": all(
            report["machine"] == reports[0]["machine"] for report in reports),
        "renderer": reports[0]["renderer"], "machine": reports[0]["machine"],
        "outcome_hashes": [report["outcome"]["hash"] for report in reports],
        "capture_identity": identity,
        "reference_machine_named": False, "b7_status": "not passed",
        "note": ("Local evidence; B7 requires owner-named machine, physical GPU and "
                 "complete Gate B review. Package manifest identity is not integrity clearance."),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", default=str(ROOT / "build" / "release"))
    parser.add_argument("--config", default="", help="multi-config subdirectory, e.g. Release")
    parser.add_argument("--out", default=str(ROOT / "build" / "evidence" / "b7"))
    parser.add_argument("--asset-root")
    parser.add_argument("--runs", type=int, default=1)
    parser.add_argument("--width", type=int, default=1920)
    parser.add_argument("--height", type=int, default=1080)
    parser.add_argument("--min-frames", type=int, default=300)
    parser.add_argument("--timeout", type=int, default=900, help="seconds per demo")
    parser.add_argument("--no-xvfb", action="store_true", help="use current display/GPU")
    args = parser.parse_args()
    if min(args.runs, args.width, args.height, args.min_frames, args.timeout) < 1:
        parser.error("run count, dimensions, frame floor and timeout must be positive")
    args.fps = args.seconds = 0
    out = ROOT / args.out
    try:
        with capture_output(out):
            executable = find_sample(ROOT / args.build_dir, args.config, "Scene3D").resolve()
            root = assets_for(executable, args.asset_root)
            args.extra = ["--asset-root", str(root)]
            identity = fingerprints(executable, root)
            prefix = xvfb_prefix(args)
            reports = []
            for i in range(1, args.runs + 1):
                def validator(path):
                    report = validate_scene3d_file(path)
                    if report["resized_during_run"]:
                        raise SystemExit("framebuffer resized during capture")
                    if fingerprints(executable, root) != identity:
                        raise SystemExit("capture inputs changed during run")
                    return report

                reports.append(run_once(
                    executable, args, out / f"run-{i}.json", out / f"run-{i}.log", prefix,
                    sample="Scene3D", gate="B7", validator=validator, timeout=args.timeout,
                ))
            summary = summarise(reports, identity)
            atomic_write_text(out / "summary.json", json.dumps(summary, indent=2,
                                                               allow_nan=False) + "\n")
    except (OSError, subprocess.TimeoutExpired) as error:
        raise SystemExit(f"B7 capture failed: {error}") from error
    print(f"B7 local capture: {out / 'summary.json'}; gate remains not passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
