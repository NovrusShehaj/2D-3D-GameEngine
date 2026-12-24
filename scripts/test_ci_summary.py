#!/usr/bin/env python3
"""Contract tests for the CI evidence summary (run with unittest discover)."""

import contextlib
import io
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

import ci_summary


class CiSummaryTests(unittest.TestCase):
    def test_head_sha_is_recorded_separately_from_checkout_sha(self):
        env = {
            "EVIDENCE_HEAD_SHA": "1111111111111111111111111111111111111111",
            "GITHUB_SHA": "2222222222222222222222222222222222222222",
        }
        with mock.patch.dict(os.environ, env, clear=False):
            self.assertEqual(ci_summary.commit_sha(), env["EVIDENCE_HEAD_SHA"])
            self.assertEqual(ci_summary.checkout_sha(), env["GITHUB_SHA"])

    def test_falls_back_to_github_sha_when_no_head_sha(self):
        env = {"GITHUB_SHA": "2222222222222222222222222222222222222222"}
        with mock.patch.dict(os.environ, env, clear=False):
            os.environ.pop("EVIDENCE_HEAD_SHA", None)
            os.environ.pop("GITHUB_HEAD_SHA", None)
            self.assertEqual(ci_summary.commit_sha(), env["GITHUB_SHA"])

    def test_missing_junit_is_a_clean_gate_failure(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            output = root / "summary.json"
            argv = [
                "ci_summary.py",
                "--label", "missing-report",
                "--build-dir", str(root / "build"),
                "--junit", str(root / "missing.xml"),
                "--min-tests", "6",
                "--json", str(output),
            ]
            env = {"EVIDENCE_HEAD_SHA": "a" * 40, "GITHUB_SHA": "b" * 40}
            with mock.patch.dict(os.environ, env, clear=False), \
                    mock.patch.object(sys, "argv", argv), \
                    contextlib.redirect_stdout(io.StringIO()), \
                    contextlib.redirect_stderr(io.StringIO()):
                os.environ.pop("GITHUB_STEP_SUMMARY", None)
                code = ci_summary.main()
            self.assertEqual(code, 1)
            record = json.loads(output.read_text(encoding="utf-8"))
            self.assertEqual(record["result"], "fail")
            self.assertEqual(record["sha"], "a" * 40)
            self.assertEqual(record["checkout_sha"], "b" * 40)
            self.assertEqual(record["counts"]["total"], 0)
            self.assertTrue(any("JUnit report missing" in p for p in record["problems"]))

    def test_valid_junit_counts_and_summary(self):
        xml = """<?xml version="1.0" encoding="UTF-8"?>
<testsuite tests="3">
  <testcase name="a" status="run" time="0.1"/>
  <testcase name="b" status="fail" time="0.2"><failure message="bad"/></testcase>
  <testcase name="c" status="notrun" time="0"/>
</testsuite>
"""
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            report = root / "unit.xml"
            report.write_text(xml, encoding="utf-8")
            tests, problems = ci_summary.read_junit([str(report)])
            self.assertEqual(problems, [])
            self.assertEqual([t["outcome"] for t in tests], ["passed", "failed", "skipped"])
            summary = root / "summary.json"
            argv = [
                "ci_summary.py",
                "--label", "sample",
                "--build-dir", str(root),
                "--junit", str(report),
                "--json", str(summary),
            ]
            with mock.patch.dict(os.environ, {"EVIDENCE_HEAD_SHA": "c" * 40},
                                  clear=False), \
                    mock.patch.object(sys, "argv", argv), \
                    contextlib.redirect_stdout(io.StringIO()):
                os.environ.pop("GITHUB_STEP_SUMMARY", None)
                self.assertEqual(ci_summary.main(), 1)
            record = json.loads(summary.read_text(encoding="utf-8"))
            self.assertEqual(record["counts"], {"passed": 1, "failed": 1, "skipped": 1, "total": 3})


if __name__ == "__main__":
    unittest.main()
