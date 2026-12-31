#!/usr/bin/env python3
"""Checks for the Gate A A10 frame-time capture helper."""

import json
from pathlib import Path
import sys
import tempfile
import unittest

import frame_time_report


def report(frames=5000, p50=4.0, p99=9.5, worst=20.0, vsync=False,
           width=1920, height=1080, renderer="llvmpipe"):
    return {
        "frames": frames,
        "frame_interval_ms": {"p50": p50, "p95": p99, "p99": p99, "max": worst},
        "budget_ms": 16.6,
        "vsync": vsync,
        "framebuffer_size": {"width": width, "height": height},
        "renderer": renderer,
        "machine": {"os": "Linux", "kernel": "Linux 6.1", "arch": "x86_64", "cpu": "test"},
    }


class SummariseTests(unittest.TestCase):
    def test_summary_reports_the_worst_p99_and_keeps_a10_open(self):
        summary = frame_time_report.summarise([report(p99=9.5), report(p99=12.25)])
        self.assertEqual(summary["runs"], 2)
        self.assertEqual(summary["frame_interval_ms_p99"]["values"], [9.5, 12.25])
        self.assertEqual(summary["frame_interval_ms_p99"]["worst"], 12.25)
        self.assertTrue(summary["budget_met_at_p99_every_run"])
        # A local capture never claims the gate item.
        self.assertFalse(summary["reference_machine_named"])
        self.assertEqual(summary["a10_status"], "not passed")

    def test_budget_flag_tracks_the_worst_run_not_the_best(self):
        summary = frame_time_report.summarise([report(p99=9.5), report(p99=17.0)])
        self.assertFalse(summary["budget_met_at_p99_every_run"])

    def test_summary_flags_an_inconsistent_environment(self):
        summary = frame_time_report.summarise(
            [report(width=1920, renderer="llvmpipe"), report(width=1280, renderer="iris")]
        )
        self.assertFalse(summary["consistent_framebuffer_size"])
        self.assertFalse(summary["consistent_renderer"])

    def test_summary_keeps_the_environment_of_the_first_run(self):
        summary = frame_time_report.summarise([report(width=2560, renderer="iris")])
        self.assertEqual(summary["framebuffer_size"], {"width": 2560, "height": 1080})
        self.assertEqual(summary["renderer"], "iris")
        self.assertEqual(summary["machine"]["cpu"], "test")


class CommandTests(unittest.TestCase):
    def args(self, **overrides):
        base = dict(width=1920, height=1080, fps=0.0, seconds=0.0, extra=None)
        base.update(overrides)
        return type("Args", (), base)()

    def test_uncapped_is_the_default_so_vsync_stays_off(self):
        command = frame_time_report.build_command(
            Path("Platformer2D"), self.args(), Path("report.json")
        )
        self.assertIn("--uncapped", command)
        self.assertNotIn("--fps", command)
        # The gate item is defined at 1920x1080.
        size = command.index("--size")
        self.assertEqual(command[size + 1], "1920x1080")
        report_at = command.index("--perf-report")
        self.assertEqual(command[report_at + 1], "report.json")

    def test_fps_paces_instead_of_running_uncapped(self):
        command = frame_time_report.build_command(
            Path("Platformer2D"), self.args(fps=60.0), Path("report.json")
        )
        self.assertNotIn("--uncapped", command)
        self.assertEqual(command[command.index("--fps") + 1], "60.0")

    def test_the_run_is_the_scripted_playthrough_with_resource_checks(self):
        command = frame_time_report.build_command(
            Path("Platformer2D"), self.args(), Path("report.json")
        )
        for required in ("--demo", "--exit-on-victory", "--check-resources", "--null-audio"):
            self.assertIn(required, command)

    def test_extra_arguments_are_appended_last(self):
        command = frame_time_report.build_command(
            Path("Platformer2D"), self.args(extra=["--loop"]), Path("report.json")
        )
        self.assertEqual(command[-1], "--loop")


class SampleLookupTests(unittest.TestCase):
    # find_sample appends .exe on Windows, so the fixtures use the same name.
    NAME = "Platformer2D.exe" if sys.platform == "win32" else "Platformer2D"

    def test_finds_the_binary_without_a_config_subdirectory(self):
        with tempfile.TemporaryDirectory() as temp:
            build = Path(temp)
            (build / self.NAME).write_bytes(b"")
            self.assertEqual(frame_time_report.find_sample(build, ""), build / self.NAME)

    def test_finds_the_binary_under_a_multi_config_subdirectory(self):
        with tempfile.TemporaryDirectory() as temp:
            build = Path(temp)
            (build / "Release").mkdir()
            (build / "Release" / self.NAME).write_bytes(b"")
            self.assertEqual(
                frame_time_report.find_sample(build, "Release"),
                build / "Release" / self.NAME,
            )

    def test_a_missing_binary_names_the_build_command(self):
        with tempfile.TemporaryDirectory() as temp:
            with self.assertRaises(SystemExit) as raised:
                frame_time_report.find_sample(Path(temp), "")
        self.assertIn("cmake --build", str(raised.exception))


class ReportValidationTests(unittest.TestCase):
    """run_once rejects a report that cannot support the gate item."""

    # Prefixes that succeed without doing anything, spelled so the suite runs on
    # Windows too: `true`/`sh` do not exist there.
    NOOP = [sys.executable, "-c", "pass"]
    NO_DISPLAY = [sys.executable, "-c", "raise SystemExit(77)"]

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.executable = self.root / "Platformer2D"
        self.executable.write_bytes(b"")
        self.report_path = self.root / "report.json"
        self.log_path = self.root / "run.log"

    def args(self, min_frames=1000):
        return type("Args", (), dict(
            width=1920, height=1080, fps=0.0, seconds=0.0, extra=None,
            min_frames=min_frames,
        ))()

    def write(self, payload):
        self.report_path.write_text(json.dumps(payload), encoding="utf-8")

    def test_rejects_a_report_with_vsync_on(self):
        self.write(report(vsync=True))
        with self.assertRaises(SystemExit) as raised:
            frame_time_report.run_once(
                self.executable, self.args(), self.report_path, self.log_path, self.NOOP
            )
        self.assertIn("vsync", str(raised.exception))

    def test_rejects_a_run_shorter_than_the_frame_floor(self):
        self.write(report(frames=10))
        with self.assertRaises(SystemExit) as raised:
            frame_time_report.run_once(
                self.executable, self.args(), self.report_path, self.log_path, self.NOOP
            )
        self.assertIn("below the --min-frames floor", str(raised.exception))

    def test_rejects_a_report_missing_the_interval_percentiles(self):
        payload = report()
        del payload["frame_interval_ms"]
        self.write(payload)
        with self.assertRaises(SystemExit) as raised:
            frame_time_report.run_once(
                self.executable, self.args(), self.report_path, self.log_path, self.NOOP
            )
        self.assertIn("frame_interval_ms", str(raised.exception))

    def test_rejects_a_build_that_predates_the_report_flag(self):
        with self.assertRaises(SystemExit) as raised:
            frame_time_report.run_once(
                self.executable, self.args(), self.report_path, self.log_path, self.NOOP
            )
        self.assertIn("rebuild the sample", str(raised.exception))

    def test_a_no_display_skip_is_reported_as_a_skip_not_a_measurement(self):
        with self.assertRaises(SystemExit) as raised:
            frame_time_report.run_once(
                self.executable, self.args(), self.report_path, self.log_path,
                self.NO_DISPLAY,
            )
        self.assertIn("no display", str(raised.exception))


if __name__ == "__main__":
    unittest.main()
