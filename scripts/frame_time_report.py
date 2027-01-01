#!/usr/bin/env python3
"""Capture a repeatable Gate A A10 frame-time report for the 2D playthrough.

Gate A A10 asks for the 99th-percentile frame interval of the Lumen Leap
playthrough on the owner-named reference machine, at 1920x1080 with vsync off.
This script runs the built sample once per repetition with the sample's own
frame-time capture and writes one JSON record per run plus a summary, so a
reference-machine result is a file the owner can attach to the gate record
instead of a hand-copied number.

The run itself is the sample's scripted autopilot (``--demo``), which replays the
bundled recording through the real window, GL context and audio mixer. The
report the sample writes (``--perf-report``) carries the interval percentiles,
the requested and actual framebuffer size, the vsync and frame-limiter state,
the GL renderer string and the OS/CPU/kernel inventory.

A10 is NOT passed by running this. The gate record in
``.agents/production-readiness-master-roadmap.md`` section 12.1 stays open until
the owner names the reference machine and this script runs there.

Examples:
  python3 scripts/frame_time_report.py --build-dir build/release
  python3 scripts/frame_time_report.py --build-dir build/release --runs 5 \\
      --out build/evidence/a10
  python3 scripts/frame_time_report.py --build-dir build/release --no-xvfb \\
      --width 1920 --height 1080 --seconds 300

The script installs nothing and builds nothing. On a host with a display and a
real GPU, pass --no-xvfb so the run uses that GPU instead of Mesa's software
rasteriser; the report records which renderer actually ran.
"""

import argparse
from contextlib import contextmanager
import json
import platform
from pathlib import Path
import re
import shutil
import statistics
import subprocess
import sys
import tempfile

from check_frame_report import ReportError, validate_file

ROOT = Path(__file__).resolve().parents[1]

DEFAULT_OUT = ROOT / "build" / "evidence" / "a10"


def find_sample(build_dir, config, sample="Platformer2D"):
    """Locate the requested sample executable for one build directory."""
    candidates = []
    if config:
        candidates.append(build_dir / config / sample)
    candidates.append(build_dir / sample)
    if sys.platform == "win32":
        candidates = [path.with_suffix(".exe") for path in candidates]
    for candidate in candidates:
        if candidate.is_file():
            return candidate
    listed = ", ".join(str(path) for path in candidates)
    raise SystemExit(
        f"{sample} not found. Looked for: {listed}. "
        f"Build it first: cmake --build --preset release --target {sample}"
    )


def xvfb_prefix(args):
    """Wrap the run in xvfb-run unless the caller wants the host display."""
    if args.no_xvfb or sys.platform == "win32":
        return []
    xvfb = shutil.which("xvfb-run")
    if xvfb is None:
        raise SystemExit(
            "xvfb-run not found. Install it (apt-get install xvfb) or pass "
            "--no-xvfb to run on the current display."
        )
    screen = f"-screen 0 {args.width}x{args.height}x24"
    return [xvfb, "-a", "-s", screen]


def build_command(executable, args, report_path):
    command = [
        str(executable),
        "--demo",
        "--exit-on-victory",
        "--check-resources",
        "--null-audio",
        "--size",
        f"{args.width}x{args.height}",
        "--perf-report",
        str(report_path),
    ]
    # A10 is specified with vsync off. --uncapped is the sample's documented
    # spelling for "no vsync and no frame limiter"; --fps N keeps vsync off but
    # paces frames, which is a different measurement.
    if args.fps:
        command.extend(["--fps", str(args.fps)])
    else:
        command.append("--uncapped")
    if args.seconds:
        command.extend(["--seconds", str(args.seconds)])
    if args.extra:
        command.extend(args.extra)
    return command


def atomic_write_text(path, content):
    """Publish only a completely written file, on the same filesystem."""
    with tempfile.TemporaryDirectory(prefix=".frame-report-", dir=path.parent) as temp:
        staged = Path(temp) / path.name
        staged.write_text(content, encoding="utf-8")
        staged.replace(path)


@contextmanager
def capture_output(out):
    """Reserve the output directory and invalidate the previous capture set."""
    out.mkdir(parents=True, exist_ok=True)
    lock = out / ".frame-time-capture.lock"
    try:
        lock.mkdir()
    except FileExistsError as error:
        raise SystemExit(
            f"{out} already has a capture lock. Use a new --out directory, "
            "or remove the lock only after confirming no capture is running."
        ) from error
    try:
        # summary.json is the completion marker. Remove it first so that no
        # failure or interruption can leave an older summary describing a new
        # (possibly partial) capture. Only our documented output names belong
        # to this set; unrelated files are not touched.
        (out / "summary.json").unlink(missing_ok=True)
        for path in out.iterdir():
            if re.fullmatch(r"run-[1-9][0-9]*\.(json|log)", path.name):
                path.unlink()
        yield
    finally:
        lock.rmdir()


def run_once(executable, args, report_path, log_path, prefix, *,
             sample="Platformer2D", gate="A10", validator=validate_file,
             timeout=None):
    # A successful child exit need not mean it wrote a report. Always pass it a
    # unique, initially nonexistent path, then publish the validated bytes.
    # Never read the final (possibly previous-run) destination.
    report_path.unlink(missing_ok=True)
    log_path.unlink(missing_ok=True)
    with tempfile.TemporaryDirectory(prefix=".frame-report-", dir=report_path.parent) as temp:
        staged = Path(temp) / report_path.name
        command = prefix + build_command(executable, args, staged)
        print("+", " ".join(command), flush=True)
        result = subprocess.run(command, cwd=ROOT, capture_output=True, text=True,
                                timeout=timeout)
        atomic_write_text(
            log_path, "$ " + " ".join(command) + "\n\n" + result.stdout + result.stderr
        )
        # 77 is the sample's documented "no display" skip, not a measurement.
        if result.returncode == 77:
            raise SystemExit(
                f"{sample} reported no display (exit 77). Run on a host with a "
                "display, or let this script use xvfb-run (drop --no-xvfb)."
            )
        if result.returncode != 0:
            raise SystemExit(
                f"{sample} exited {result.returncode}; see {log_path}\n"
                f"{result.stdout[-2000:]}{result.stderr[-2000:]}"
            )
        if not staged.is_file():
            raise SystemExit(
                f"{sample} wrote no fresh report for {report_path}; see {log_path}. "
                "The build may predate --perf-report, so rebuild the sample."
            )
        try:
            report = validator(staged)
        except (ReportError, OSError, UnicodeError) as error:
            raise SystemExit(f"Invalid fresh report for {report_path}: {error}") from error

        requested = report["requested_size"]
        if (requested["width"], requested["height"]) != (args.width, args.height):
            raise SystemExit(
                f"{report_path} reports a different requested size than the capture command."
            )
        if report["resolution_matches_request"] is not True:
            actual = report["framebuffer_size"]
            raise SystemExit(
                f"{report_path} ran at {actual['width']}x{actual['height']}, not the "
                f"requested {requested['width']}x{requested['height']}. {gate} is "
                "specified at the requested resolution; check for a tiling window "
                "manager, a HiDPI scale or a compositor that resized the window."
            )
        if report["frames"] < args.min_frames:
            raise SystemExit(
                f"{report_path} recorded {report['frames']} frames, below the "
                f"--min-frames floor of {args.min_frames}."
            )
        if not report["outcome"]["victory"] and not args.seconds:
            raise SystemExit(
                f"{report_path} did not reach victory, so it is not a playthrough "
                "measurement. Pass --seconds to record a timed capture instead."
            )
        staged.replace(report_path)
        return report


def summarise(reports):
    """Aggregate the per-run p99 values and the environment they share."""
    p99s = [report["frame_interval_ms"]["p99"] for report in reports]
    p50s = [report["frame_interval_ms"]["p50"] for report in reports]
    maxima = [report["frame_interval_ms"]["max"] for report in reports]
    first = reports[0]
    sizes = {(report["framebuffer_size"]["width"], report["framebuffer_size"]["height"])
             for report in reports}
    renderers = {report["renderer"] for report in reports}
    return {
        "schema": "gameengine.frame_time_summary.v2",
        "sample": "Platformer2D",
        "gate_item": "A10",
        "runs": len(reports),
        "frame_interval_ms_p99": {
            "values": p99s,
            "median": statistics.median(p99s),
            "worst": max(p99s),
        },
        "frame_interval_ms_p50": {
            "values": p50s,
            "median": statistics.median(p50s),
        },
        "frame_interval_ms_max": {
            "values": maxima,
            "worst": max(maxima),
        },
        "frames": [report["frames"] for report in reports],
        "budget_ms": first["budget_ms"],
        "budget_met_at_p99_every_run": all(p99 <= first["budget_ms"] for p99 in p99s),
        "vsync": first["vsync"],
        "requested_size": {"width": first["requested_size"]["width"],
                           "height": first["requested_size"]["height"]},
        "framebuffer_size": {"width": first["framebuffer_size"]["width"],
                             "height": first["framebuffer_size"]["height"]},
        "consistent_framebuffer_size": len(sizes) == 1,
        # run_once already rejects a mismatch; this records it so a reader of the
        # summary alone can see the run was at the requested resolution.
        "resolution_matches_request": all(
            report["resolution_matches_request"] for report in reports
        ),
        "resized_during_run": any(report.get("resized_during_run", False)
                                  for report in reports),
        "victory_every_run": all(report["outcome"]["victory"] for report in reports),
        "renderer": first["renderer"],
        "consistent_renderer": len(renderers) == 1,
        "machine": first["machine"],
        "python": platform.python_version(),
        "reference_machine_named": False,
        "a10_status": "not passed",
        "note": (
            "Captured by scripts/frame_time_report.py. A10 requires the owner-named "
            "reference machine; this record is evidence, not a gate pass. The "
            "hostname is deliberately not recorded, because this file is meant to "
            "be committed as evidence."
        ),
    }


def main():
    parser = argparse.ArgumentParser(
        description="Capture a repeatable Gate A A10 frame-time report.",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog=__doc__.split("Examples:", 1)[1],
    )
    parser.add_argument(
        "--build-dir",
        default=str(ROOT / "build" / "release"),
        help="build directory holding Platformer2D (default: build/release)",
    )
    parser.add_argument(
        "--config",
        default="",
        help="multi-config generator subdirectory, e.g. Release (default: none)",
    )
    parser.add_argument(
        "--out",
        default=str(DEFAULT_OUT),
        help=f"output directory for reports and logs (default: {DEFAULT_OUT})",
    )
    parser.add_argument("--runs", type=int, default=1,
                        help="playthroughs to record (default: 1)")
    parser.add_argument("--width", type=int, default=1920, help="window width (default: 1920)")
    parser.add_argument("--height", type=int, default=1080, help="window height (default: 1080)")
    parser.add_argument("--fps", type=float, default=0.0,
                        help="pace frames at this rate instead of running uncapped")
    parser.add_argument("--seconds", type=float, default=0.0,
                        help="stop after this many seconds instead of at victory")
    parser.add_argument("--min-frames", type=int, default=1000,
                        help="fail when a run records fewer frames (default: 1000)")
    parser.add_argument("--no-xvfb", action="store_true",
                        help="use the current display/GPU instead of xvfb-run")
    parser.add_argument("--extra", nargs=argparse.REMAINDER,
                        help="extra Platformer2D arguments, after --")
    args = parser.parse_args()

    if args.runs < 1:
        raise SystemExit("--runs must be at least 1")
    build_dir = Path(args.build_dir)
    if not build_dir.is_absolute():
        build_dir = ROOT / build_dir
    out = Path(args.out)
    if not out.is_absolute():
        out = ROOT / out
    try:
        with capture_output(out):
            # Invalidate old outputs even if a new invocation cannot locate
            # the sample or display wrapper.
            executable = find_sample(build_dir, args.config)
            prefix = xvfb_prefix(args)
            reports = []
            for index in range(args.runs):
                report_path = out / f"run-{index + 1}.json"
                log_path = out / f"run-{index + 1}.log"
                try:
                    reports.append(run_once(executable, args, report_path, log_path, prefix))
                except SystemExit as error:
                    # Completed current-run files remain for diagnosis; no
                    # summary describes an incomplete capture set.
                    print(
                        f"run {index + 1}/{args.runs} failed after {index} completed run(s); "
                        f"no summary.json was written. Output: {out}",
                        flush=True,
                    )
                    raise SystemExit(str(error)) from error
                interval = reports[-1]["frame_interval_ms"]
                print(
                    f"run {index + 1}/{args.runs}: frames={reports[-1]['frames']} "
                    f"p50={interval['p50']:.3f}ms p99={interval['p99']:.3f}ms "
                    f"max={interval['max']:.3f}ms",
                    flush=True,
                )

            summary = summarise(reports)
            summary_path = out / "summary.json"
            atomic_write_text(summary_path, json.dumps(summary, indent=2, allow_nan=False) + "\n")
    except OSError as error:
        raise SystemExit(f"Capture artifact I/O failed: {error}") from error

    print(
        f"\np99 over {summary['runs']} run(s): "
        f"median={summary['frame_interval_ms_p99']['median']:.3f}ms "
        f"worst={summary['frame_interval_ms_p99']['worst']:.3f}ms "
        f"budget={summary['budget_ms']}ms "
        f"met={summary['budget_met_at_p99_every_run']}",
        flush=True,
    )
    print(f"renderer: {summary['renderer']}", flush=True)
    print(f"summary: {summary_path}", flush=True)
    print(
        "A10 remains open: this is a local capture until it runs on the "
        "owner-named reference machine.",
        flush=True,
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
