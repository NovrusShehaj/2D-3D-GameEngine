"""Independent-build evidence inventory tests (no actual build in unit suite)."""
from pathlib import Path
import tempfile
import unittest
import check_release_parity as parity


class ReleaseParityTests(unittest.TestCase):
    def test_independent_inventory_compares_content_not_path(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            first, second = root / "long path", root / "short"
            for directory in (first, second):
                directory.mkdir()
                (directory / "binary").write_bytes(b"fixture")
            self.assertFalse(any(parity.compare(parity.inventory(first),
                                                parity.inventory(second)).values()))
            (second / "binary").write_bytes(b"changed")
            (second / "extra").write_bytes(b"more")
            (first / "missing").write_bytes(b"missing")
            self.assertEqual(parity.compare(parity.inventory(first), parity.inventory(second)),
                             {"missing_in_second": ["missing"],
                              "extra_in_second": ["extra"], "changed": ["binary"]})

    def test_empty_inventory_is_not_evidence(self):
        with tempfile.TemporaryDirectory() as temp:
            with self.assertRaises(ValueError):
                parity.inventory(Path(temp))


if __name__ == "__main__":
    unittest.main()
