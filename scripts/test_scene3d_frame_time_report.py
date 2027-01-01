"""Synthetic B7 validation and real subprocess publication regressions."""
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

import scene3d_frame_time_report as capture
from check_frame_report import ReportError
from check_scene3d_frame_report import SCHEMA, validate_scene3d
import test_frame_time_report as a10


def fixture(**overrides):
    obj = a10.report()
    obj.update(schema=SCHEMA, sample="Scene3D", gate_item="B7",
               reference_machine_named=False, b7_status="not passed",
               renderer_frames=obj["frames"], gpu_samples=2,
               gpu_missing_frames=obj["frames"] - 2, max_gpu_result_lag_frames=2,
               renderer_gpu_ms={"p50": 1.0, "p95": 2.0, "p99": 2.0, "max": 2.0},
               paired_frame_cpu_ms={"p50": 0.5, "p95": 1.0, "p99": 1.0, "max": 1.0})
    obj.update(overrides)
    return obj


class ValidationTests(unittest.TestCase):
    def test_correct_fixture_and_missing_gpu(self):
        self.assertEqual(validate_scene3d(fixture())["gpu_samples"], 2)
        payload = fixture(gpu_samples=0, gpu_missing_frames=5000,
                          renderer_gpu_ms=None, paired_frame_cpu_ms=None,
                          max_gpu_result_lag_frames=0)
        self.assertIsNone(validate_scene3d(payload)["renderer_gpu_ms"])
        self.assertFalse(capture.summarise([payload], {})["gpu_breakdown_available_every_run"])

    def test_reject_inconsistent_or_unsafe_reports(self):
        cases = [
            {"gpu_samples": -1}, {"gpu_samples": 5001}, {"gpu_missing_frames": 5},
            {"max_gpu_result_lag_frames": 0}, {"renderer_gpu_ms": None},
            {"renderer_gpu_ms": {"p50": 1.0, "p95": 2.0, "p99": float("inf"), "max": 4.0}},
            {"paired_frame_cpu_ms": {"p50": 4.0, "p95": 2.0, "p99": 3.0, "max": 4.0}},
            {"budget_met_at_p99": False}, {"resized_during_run": True},
            {"reference_machine_named": True}, {"b7_status": "passed"},
            {"frame_limiter_fps": 30}, {"frames": 5001},
            {"renderer": "unavailable"},
        ]
        for change in cases:
            with self.subTest(change=change), self.assertRaises(ReportError):
                validate_scene3d(fixture(**change))

    def test_summary_can_never_qualify_reference_machine(self):
        summary = capture.summarise([fixture()], {"executable_sha256": "fixture"})
        self.assertEqual(summary["b7_status"], "not passed")
        self.assertFalse(summary["reference_machine_named"])
        self.assertEqual(summary["gpu_samples"], [2])


class PublicationTests(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        root = Path(self.directory.name)
        self.out = root / "out"
        self.build = root / "build"
        self.build.mkdir()
        self.sample = self.build / ("Scene3D.exe" if sys.platform == "win32" else "Scene3D")
        self.sample.write_bytes(b"synthetic executable")
        self.assets = self.build / "assets" / "scene3d"
        self.assets.mkdir(parents=True)
        (self.assets / "demo.rec").write_bytes(b"synthetic demo")

    def invoke(self, prefix, runs=1):
        argv = ["scene3d_frame_time_report.py", "--build-dir", str(self.build),
                "--out", str(self.out), "--runs", str(runs), "--no-xvfb"]
        with patch.object(sys, "argv", argv), patch.object(capture, "xvfb_prefix",
                                                         return_value=prefix):
            return capture.main()

    def test_repeat_and_failure_invalidates_old_set(self):
        writer = a10.ReportValidationTests.writer(fixture())
        self.assertEqual(self.invoke(writer, runs=2), 0)
        self.assertEqual(self.invoke(writer), 0)
        self.assertFalse((self.out / "run-2.json").exists())
        self.assertTrue((self.out / "summary.json").is_file())
        with self.assertRaisesRegex(SystemExit, "no fresh report"):
            self.invoke(a10.ReportValidationTests.NOOP)
        self.assertFalse((self.out / "run-1.json").exists())
        self.assertFalse((self.out / "summary.json").exists())

    def test_resize_rejected_even_if_final_size_matches(self):
        data = fixture(resized_during_run=True)
        data["framebuffer_size_min"] = {"width": 1280, "height": 720}
        with self.assertRaisesRegex(SystemExit, "resized"):
            self.invoke(a10.ReportValidationTests.writer(data))
        self.assertFalse((self.out / "run-1.json").exists())

    def test_change_identity_invalidates_capture(self):
        prefix = a10.ReportValidationTests.writer(fixture())
        with patch.object(capture, "fingerprints", side_effect=[{"id": "old"}, {"id": "new"}]):
            with self.assertRaisesRegex(SystemExit, "inputs changed"):
                self.invoke(prefix)
        self.assertFalse((self.out / "summary.json").exists())

    def test_summary_records_actual_fingerprints(self):
        self.invoke(a10.ReportValidationTests.writer(fixture()))
        summary = json.loads((self.out / "summary.json").read_text())
        self.assertEqual(summary["capture_identity"]["executable_sha256"],
                         capture.digest(self.sample))
        self.assertEqual(summary["capture_identity"]["demo_sha256"],
                         capture.digest(self.assets / "demo.rec"))
        self.assertIsNone(summary["capture_identity"]["package_manifest_sha256"])


if __name__ == "__main__":
    unittest.main()
