"""Exercise actual AssetCooker CLI using only disposable synthetic contents."""
import pathlib
import subprocess
import sys
import tempfile
import unittest

COOKER = pathlib.Path(sys.argv.pop(1)).resolve()


class CookerTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="engine cooker ")
        self.addCleanup(self.temp.cleanup)
        self.root = pathlib.Path(self.temp.name)
        self.a = self.root / "product one"
        self.b = self.root / "product two"
        for product in (self.a, self.b):
            product.mkdir()
            (product / "text.txt").write_bytes(b"test document\n")
            (product / "image.bin").write_bytes(bytes(range(16)))
            (product / "empty.bin").touch()
        self.archive = self.root / "first.pack"

    def run_cooker(self, *args, success=True):
        result = subprocess.run(
            [str(COOKER), *(str(arg) for arg in args)],
            cwd=self.root, text=True, capture_output=True, timeout=30, check=False,
        )
        self.assertEqual(result.returncode, 0 if success else 1, result.stdout + result.stderr)
        return result.stdout

    def baseline(self):
        self.run_cooker("--files", self.a, self.archive, "image", "image.bin",
                        "text", "text.txt", "empty", "empty.bin")
        return self.archive.read_bytes()

    def test_independent_roots_and_reordered_inputs(self):
        before = self.baseline()
        second = self.root / "second.pack"
        self.run_cooker("--files", self.b, second, "empty", "empty.bin",
                        "text", "text.txt", "image", "image.bin")
        self.assertEqual(before, second.read_bytes())
        self.assertIn("verified entries=3", self.run_cooker("--verify", second))

    def test_failed_cook_preserves_archive(self):
        before = self.baseline()
        for pairs in (("x", "missing"), ("../x", "text.txt"),
                      ("x", "../outside.bin"), ("x", "text.txt", "x", "image.bin"),
                      ("x", ".")):
            with self.subTest(pairs=pairs):
                self.run_cooker("--files", self.a, self.archive, *pairs, success=False)
                self.assertEqual(before, self.archive.read_bytes())
        oversized = self.a / "oversized.bin"
        with oversized.open("wb") as f:
            f.truncate(64 * 1024 * 1024 + 1)
        self.run_cooker("--files", self.a, self.archive, "x", oversized.name, success=False)
        self.assertEqual(before, self.archive.read_bytes())
        self.run_cooker("--verify", self.archive)

    def test_outside_root_symlink_rejected(self):
        before = self.baseline()
        outside = self.root / "outside.bin"
        outside.write_bytes(b"synthetic out-of-root fixture")
        try:
            (self.a / "link.bin").symlink_to(outside)
        except (OSError, NotImplementedError):
            self.skipTest("symlinks unsupported or not permitted on this host")
        self.run_cooker("--files", self.a, self.archive, "x", "link.bin", success=False)
        self.assertEqual(before, self.archive.read_bytes())

    def test_verifier_rejects_malformed_archive(self):
        before = self.baseline()
        corrupt = self.root / "corrupt.pack"
        for offset in (8, 26, 28, len(before) - 1):
            with self.subTest(offset=offset):
                changed = bytearray(before)
                changed[offset] ^= 0x80
                corrupt.write_bytes(changed)
                self.run_cooker("--verify", corrupt, success=False)
        for changed in (before[:-1], before + b"x"):
            corrupt.write_bytes(changed)
            self.run_cooker("--verify", corrupt, success=False)

    def test_terrain_mode_and_strict_dimensions(self):
        self.run_cooker("--terrain-grid", self.archive, 2, 2)
        before = self.archive.read_bytes()
        self.assertIn("verified entries=4", self.run_cooker("--verify", self.archive))
        for invalid in ("1junk", "0", "513"):
            self.run_cooker("--terrain-grid", self.archive, invalid, 1, success=False)
            self.assertEqual(before, self.archive.read_bytes())
        self.run_cooker("--terrain-grid", self.archive, 2, 2)
        self.assertEqual(before, self.archive.read_bytes())


if __name__ == "__main__":
    unittest.main()
