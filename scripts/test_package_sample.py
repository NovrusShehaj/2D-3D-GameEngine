#!/usr/bin/env python3
"""Checks for packaging helpers and required notices."""

import contextlib
import hashlib
import io
import pathlib
import tempfile
import unittest
from unittest import mock

import package_sample


class PackageSampleTests(unittest.TestCase):
    def test_every_sample_has_license_and_notice_sources(self):
        for sample in package_sample.SAMPLES.values():
            for library in sample["libraries"]:
                candidates = [package_sample.ROOT / "third_party" / library / name
                              for name in ("LICENSE", "LICENSE.txt")]
                self.assertTrue(any(path.is_file() for path in candidates),
                                f"missing licence for {library}")
        for notice in package_sample.NOTICE_FILES:
            self.assertTrue((package_sample.ROOT / "docs" / "dependency-notices" / notice).is_file(),
                            f"missing notice {notice}")
        self.assertIn("stb_vorbis.txt", package_sample.NOTICE_FILES)

    def test_windows_dll_classification(self):
        self.assertTrue(package_sample.is_windows_system_dll("KERNEL32.dll"))
        self.assertTrue(package_sample.is_windows_system_dll("api-ms-win-crt-runtime-l1-1-0.dll"))
        self.assertTrue(package_sample.is_windows_system_dll("VCRUNTIME140.dll"))
        self.assertFalse(package_sample.is_windows_system_dll("glfw3.dll"))
        self.assertFalse(package_sample.is_windows_system_dll("VCRUNTIME140D.dll"))

    def test_manifest_and_reproducible_archives(self):
        with tempfile.TemporaryDirectory() as temp:
            root = pathlib.Path(temp)
            target = root / "Demo-1-linux"
            (target / "assets").mkdir(parents=True)
            (target / "Demo").write_bytes(b"binary")
            (target / "assets" / "a.txt").write_text("hello", encoding="utf-8")
            manifest = package_sample.write_manifest(target, "Demo-1-linux")
            lines = manifest.read_text(encoding="utf-8").splitlines()
            self.assertEqual(len(lines), 2)
            digest, name = lines[0].split("  ", 1)
            self.assertTrue(name.startswith("Demo-1-linux/"))
            self.assertEqual(len(digest), 64)
            first = root / "a.tar.gz"
            second = root / "b.tar.gz"
            package_sample.write_tar_gz(first, target, "Demo-1-linux")
            package_sample.write_tar_gz(second, target, "Demo-1-linux")
            self.assertEqual(hashlib.sha256(first.read_bytes()).hexdigest(),
                             hashlib.sha256(second.read_bytes()).hexdigest())

    def test_verify_isolates_windows_user_data(self):
        source = (package_sample.ROOT / "scripts" / "package_sample.py").read_text(encoding="utf-8")
        self.assertIn('environment["APPDATA"]', source)
        self.assertIn('environment["LOCALAPPDATA"]', source)
        self.assertIn("missing bundled DLL", source)
        self.assertIn("--verify-structure", source)

    def test_structural_verify_checks_archive_without_launching_game(self):
        sample = {"executable": "Demo", "libraries": (), "required": ()}
        with tempfile.TemporaryDirectory() as temp:
            root = pathlib.Path(temp)
            target = root / "Demo-1"
            (target / "licenses").mkdir(parents=True)
            (target / "Demo").write_bytes(b"not a real executable")
            for document in ("LICENSE", "THIRD_PARTY.md", "README.txt"):
                (target / document).write_text("notice", encoding="utf-8")
            for notice in package_sample.NOTICE_FILES:
                (target / "licenses" / notice).write_text("notice", encoding="utf-8")
            package_sample.write_manifest(target, "Demo-1")
            archive = root / "Demo-1.zip"
            package_sample.write_zip(archive, target, "Demo-1")
            output = io.StringIO()
            with mock.patch("package_sample.shutil.which", return_value=None), \
                    mock.patch("package_sample.ldd", return_value=[]), \
                    mock.patch("package_sample.subprocess.run") as run, \
                    contextlib.redirect_stdout(output):
                result = package_sample.verify(sample, archive, "Demo-1", run=False)
            self.assertEqual(result, 0)
            self.assertIn("package structure verification passed", output.getvalue())
            run.assert_not_called()
            # A missing rendered notice fails the structural check.
            (target / "licenses" / "stb_vorbis.txt").unlink()
            package_sample.write_manifest(target, "Demo-1")
            package_sample.write_zip(archive, target, "Demo-1")
            stderr = io.StringIO()
            with mock.patch("package_sample.shutil.which", return_value=None), \
                    mock.patch("package_sample.ldd", return_value=[]), \
                    mock.patch("package_sample.subprocess.run"), \
                    contextlib.redirect_stderr(stderr):
                result = package_sample.verify(sample, archive, "Demo-1", run=False)
            self.assertEqual(result, 1)
            self.assertIn("licenses/stb_vorbis.txt", stderr.getvalue())


if __name__ == "__main__":
    unittest.main()
