#!/usr/bin/env python3
"""Checks for the Gate A A10 frame-time capture helper."""

import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

import frame_time_report


def report(frames=5000, p50=4.0, p99=9.5, worst=20.0, vsync=False,
           width=1920, height=1080, renderer="llvmpipe", victory=True,
           resized=False):
    return {
        "schema": "gameengine.frame_time_report.v2",
        "sample": "Platformer2D",
        "gate_item": "A10",
        "generated_utc": "2026-12-31T00:00:00Z",
        "frames": frames,
        "rendered_frames": frames + 1,
        "frame_cpu_ms": {"p50": 0.5, "p99": 1.0},
        "frame_interval_ms": {"p50": p50, "p95": p99, "p99": p99, "max": worst},
        "budget_ms": 16.6,
        "budget_met_at_p99": p99 <= 16.6,
        "vsync": vsync,
        "frame_limiter_fps": 0,
        "requested_size": {"width": 1920, "height": 1080},
        "framebuffer_size": {"width": width, "height": height},
        "framebuffer_size_first": {"width": width, "height": height},
        "framebuffer_size_min": {"width": width, "height": height},
        "framebuffer_size_max": {"width": width, "height": height},
        "resolution_matches_request": (width, height) == (1920, 1080),
        "resized_during_run": resized,
        "renderer": renderer,
        "outcome": {"victory": victory, "hash": "97471a34fb57eaac"},
        "machine": {"os": "Linux", "kernel": "Linux 6.1", "arch": "x86_64", "cpu": "test"},
        "note": "local capture fixture",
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

    def test_summary_records_the_resolution_verdict(self):
        summary = frame_time_report.summarise([report()])
        self.assertTrue(summary["resolution_matches_request"])
        self.assertEqual(summary["requested_size"], {"width": 1920, "height": 1080})
        self.assertFalse(summary["resized_during_run"])

    def test_summary_flags_a_run_that_resized(self):
        summary = frame_time_report.summarise([report(resized=True)])
        self.assertTrue(summary["resized_during_run"])

    def test_summary_records_whether_every_run_reached_victory(self):
        self.assertTrue(frame_time_report.summarise([report()])["victory_every_run"])
        self.assertFalse(
            frame_time_report.summarise([report(), report(victory=False)])["victory_every_run"]
        )

    def test_summary_does_not_record_the_hostname(self):
        # This file is meant to be committed as evidence, so a machine hostname
        # must not travel with it.
        self.assertNotIn("hostname", frame_time_report.summarise([report()]))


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

    def args(self, min_frames=1000, seconds=0.0):
        return type("Args", (), dict(
            width=1920, height=1080, fps=0.0, seconds=seconds, extra=None,
            min_frames=min_frames,
        ))()

    @staticmethod
    def writer(payload, exit_code=0):
        # A portable synthetic child writes the *actual* --perf-report argument
        # of this invocation (which is no longer the final destination).
        return [
            sys.executable, "-c",
            "from pathlib import Path; import sys; "
            "Path(sys.argv[sys.argv.index('--perf-report') + 1]).write_text("
            f"{json.dumps(payload)!r}, encoding='utf-8'); raise SystemExit({exit_code})",
        ]

    def test_rejects_a_report_with_vsync_on(self):
        prefix = self.writer(report(vsync=True))
        with self.assertRaises(SystemExit) as raised:
            frame_time_report.run_once(
                self.executable, self.args(), self.report_path, self.log_path, prefix
            )
        self.assertIn("vsync", str(raised.exception))

    def test_rejects_a_run_that_did_not_get_the_requested_resolution(self):
        # A10 is specified at 1920x1080; a tiling WM or HiDPI scale can hand back
        # something else, which is exactly the caveat on the older local baseline.
        prefix = self.writer(report(width=1920, height=1048))
        with self.assertRaises(SystemExit) as raised:
            frame_time_report.run_once(
                self.executable, self.args(), self.report_path, self.log_path, prefix
            )
        message = str(raised.exception)
        self.assertIn("1920x1048", message)
        self.assertIn("requested 1920x1080", message)

    def test_rejects_a_run_that_did_not_reach_victory(self):
        prefix = self.writer(report(victory=False))
        with self.assertRaises(SystemExit) as raised:
            frame_time_report.run_once(
                self.executable, self.args(), self.report_path, self.log_path, prefix
            )
        self.assertIn("did not reach victory", str(raised.exception))

    def test_a_timed_capture_does_not_need_victory(self):
        # --seconds asks for a timed capture, so a run that ends on the clock is
        # still a measurement.
        prefix = self.writer(report(victory=False))
        accepted = frame_time_report.run_once(
            self.executable, self.args(seconds=30.0), self.report_path, self.log_path, prefix
        )
        self.assertFalse(accepted["outcome"]["victory"])

    def test_rejects_a_run_shorter_than_the_frame_floor(self):
        prefix = self.writer(report(frames=10))
        with self.assertRaises(SystemExit) as raised:
            frame_time_report.run_once(
                self.executable, self.args(), self.report_path, self.log_path, prefix
            )
        self.assertIn("below the --min-frames floor", str(raised.exception))

    def test_rejects_a_report_missing_the_interval_percentiles(self):
        payload = report()
        del payload["frame_interval_ms"]
        prefix = self.writer(payload)
        with self.assertRaises(SystemExit) as raised:
            frame_time_report.run_once(
                self.executable, self.args(), self.report_path, self.log_path, prefix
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


    def test_does_not_accept_an_existing_report_when_child_writes_nothing(self):
        self.report_path.write_text(json.dumps(report()), encoding="utf-8")
        with self.assertRaisesRegex(SystemExit, "no fresh report"):
            frame_time_report.run_once(
                self.executable, self.args(), self.report_path, self.log_path, self.NOOP
            )
        self.assertFalse(self.report_path.exists())
        self.assertTrue(self.log_path.exists())

    def test_publishes_only_fresh_valid_report_bytes(self):
        self.report_path.write_text(json.dumps(report(p99=5.0)), encoding="utf-8")
        payload = report(p99=12.0)
        accepted = frame_time_report.run_once(
            self.executable, self.args(), self.report_path, self.log_path, self.writer(payload)
        )
        self.assertEqual(accepted, payload)
        self.assertEqual(json.loads(self.report_path.read_text(encoding="utf-8")), payload)
        self.assertEqual(list(self.root.glob(".frame-report-*")), [])

    def test_failed_child_with_valid_report_does_not_publish(self):
        with self.assertRaisesRegex(SystemExit, "exited 1"):
            frame_time_report.run_once(
                self.executable, self.args(), self.report_path, self.log_path,
                self.writer(report(), exit_code=1),
            )
        self.assertFalse(self.report_path.exists())
        self.assertTrue(self.log_path.exists())
        self.assertEqual(list(self.root.glob(".frame-report-*")), [])

    def test_rejects_a_truncated_report_and_cleans_staging(self):
        prefix = [
            sys.executable, "-c",
            "from pathlib import Path; import sys; "
            "Path(sys.argv[sys.argv.index('--perf-report') + 1]).write_text('{')",
        ]
        with self.assertRaisesRegex(SystemExit, "not valid JSON"):
            frame_time_report.run_once(
                self.executable, self.args(), self.report_path, self.log_path, prefix
            )
        self.assertFalse(self.report_path.exists())
        self.assertEqual(list(self.root.glob(".frame-report-*")), [])

    def test_rejects_non_finite_percentile(self):
        payload = report()
        payload["frame_interval_ms"]["max"] = float("inf")
        with self.assertRaisesRegex(SystemExit, "finite non-negative"):
            frame_time_report.run_once(
                self.executable, self.args(), self.report_path, self.log_path,
                self.writer(payload),
            )
        self.assertFalse(self.report_path.exists())


class CapturePublicationTests(unittest.TestCase):
    """Exercise the CLI with a portable synthetic report-writing child."""

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        root = Path(self.temp.name)
        self.out = root / "output"
        self.out.mkdir()
        self.build = root / "build"
        self.build.mkdir()
        self.sample = self.build / SampleLookupTests.NAME
        self.sample.write_bytes(b"")
        self.summary = self.out / "summary.json"
        self.run1 = self.out / "run-1.json"
        self.run2 = self.out / "run-2.json"
        self.other = self.out / "notes.txt"
        self.other.write_text("keep", encoding="utf-8")

    def invoke(self, prefix, runs=1):
        args = ["frame_time_report.py", "--build-dir", str(self.build),
                "--out", str(self.out), "--runs", str(runs), "--no-xvfb"]
        with patch.object(sys, "argv", args), patch.object(
            frame_time_report, "xvfb_prefix", return_value=prefix
        ):
            return frame_time_report.main()

    def success(self, runs=1, p99=9.5):
        self.assertEqual(
            self.invoke(ReportValidationTests.writer(report(p99=p99)), runs), 0
        )

    def test_repeated_capture_replaces_evidence_and_preserves_unrelated_files(self):
        self.success(runs=2, p99=9.5)
        self.assertTrue(self.run2.is_file())
        self.success(runs=1, p99=12.5)
        summary = json.loads(self.summary.read_text(encoding="utf-8"))
        self.assertEqual(summary["runs"], 1)
        self.assertEqual(summary["frame_interval_ms_p99"]["values"], [12.5])
        self.assertFalse(self.run2.exists())
        self.assertFalse((self.out / "run-2.log").exists())
        self.assertEqual(self.other.read_text(encoding="utf-8"), "keep")
        self.assertFalse((self.out / ".frame-time-capture.lock").exists())

    def test_failed_rerun_invalidates_old_summary_and_reports(self):
        self.success(runs=2)
        with self.assertRaisesRegex(SystemExit, "no fresh report"):
            self.invoke(ReportValidationTests.NOOP)
        self.assertFalse(self.summary.exists())
        self.assertFalse(self.run1.exists())
        self.assertFalse(self.run2.exists())

    def test_missing_sample_invalidates_old_summary(self):
        self.success()
        self.sample.unlink()
        with self.assertRaisesRegex(SystemExit, "not found"):
            self.invoke(ReportValidationTests.NOOP)
        self.assertFalse(self.summary.exists())
        self.assertFalse(self.run1.exists())

    def test_interrupted_second_run_preserves_only_current_completed_evidence(self):
        self.success(runs=2, p99=5.0)
        original = frame_time_report.run_once
        calls = []

        def interrupt_second(*args):
            calls.append(args)
            if len(calls) == 2:
                raise KeyboardInterrupt
            return original(*args)

        with patch.object(frame_time_report, "run_once", side_effect=interrupt_second):
            with self.assertRaises(KeyboardInterrupt):
                self.invoke(ReportValidationTests.writer(report(p99=12.0)), runs=2)
        self.assertFalse(self.summary.exists())
        self.assertEqual(
            json.loads(self.run1.read_text(encoding="utf-8"))["frame_interval_ms"]["p99"], 12.0
        )
        self.assertFalse(self.run2.exists())
        self.assertFalse((self.out / ".frame-time-capture.lock").exists())

    def test_second_run_failure_does_not_publish_summary(self):
        self.success(runs=2)
        original = frame_time_report.run_once
        calls = []

        def fail_second(executable, args, report_path, log_path, prefix):
            calls.append(report_path)
            return original(executable, args, report_path, log_path,
                            prefix if len(calls) == 1 else ReportValidationTests.NOOP)

        with patch.object(frame_time_report, "run_once", side_effect=fail_second):
            with self.assertRaisesRegex(SystemExit, "no fresh report"):
                self.invoke(ReportValidationTests.writer(report()), runs=2)
        self.assertTrue(self.run1.is_file())
        self.assertFalse(self.run2.exists())
        self.assertFalse(self.summary.exists())

    def test_concurrent_capture_refuses_without_touching_existing_outputs(self):
        self.success()
        before = self.summary.read_bytes()
        lock = self.out / ".frame-time-capture.lock"
        lock.mkdir()
        with self.assertRaisesRegex(SystemExit, "capture lock"):
            self.invoke(ReportValidationTests.NOOP)
        self.assertEqual(self.summary.read_bytes(), before)
        self.assertTrue(lock.is_dir())

    def test_interrupted_atomic_publish_cleans_staging_without_partial_summary(self):
        with patch.object(Path, "replace", side_effect=OSError("simulated publication failure")):
            with self.assertRaisesRegex(OSError, "simulated publication failure"):
                frame_time_report.atomic_write_text(self.summary, '{"partial": true}')
        self.assertFalse(self.summary.exists())
        self.assertEqual(list(self.out.glob(".frame-report-*")), [])


if __name__ == "__main__":
    unittest.main()
