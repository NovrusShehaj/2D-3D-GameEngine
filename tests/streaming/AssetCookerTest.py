"""Exercise actual AssetCooker CLI using only disposable synthetic contents."""
import hashlib
import json
import pathlib
import struct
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

    def manifest(self, product, assets, *, reverse=False):
        entries = []
        for asset_id, path, deps in assets:
            source = product / path
            digest = hashlib.sha256(source.read_bytes()).hexdigest()
            entries.append(dict(id=asset_id, path=path, sha256=digest,
                                required=True, dependencies=deps))
        if reverse:
            entries.reverse()
        file = product / "manifest.json"
        file.write_text(json.dumps(dict(schema="gameengine.asset_manifest.v1",
                                        assets=entries)), encoding="utf-8")
        return file

    def test_manifest_independent_roots_and_dependency_order(self):
        assets = [("level.map", "level.json", ["texture.tiles"]),
                  ("texture.tiles", "image.bin", []),
                  ("text", "text.txt", [])]
        for product in (self.a, self.b):
            (product / "level.json").write_bytes(b'{"level": 1}')
        first = self.manifest(self.a, assets)
        second = self.manifest(self.b, assets, reverse=True)
        self.run_cooker("--manifest", self.a, first, self.archive)
        other = self.root / "second.pack"
        self.run_cooker("--manifest", self.b, second, other)
        self.assertEqual(self.archive.read_bytes(), other.read_bytes())
        self.assertIn("verified entries=3", self.run_cooker("--verify", other))
        archive = other.read_bytes()
        count = struct.unpack_from("<I", archive, 12)[0]
        position = 24
        names = []
        for _ in range(count):
            length = struct.unpack_from("<H", archive, position)[0]
            names.append(archive[position + 28:position + 28 + length].decode("ascii"))
            position += 28 + length
        self.assertEqual(names, ["level.map", "text", "texture.tiles"])

    def test_manifest_failure_preserves_archive(self):
        before = self.baseline()
        assets = [("text", "text.txt", ["data"]), ("data", "image.bin", [])]
        manifest = self.manifest(self.a, assets)
        (self.a / "image.bin").write_bytes(b"changed synthetic bytes")
        self.run_cooker("--manifest", self.a, manifest, self.archive, success=False)
        self.assertEqual(before, self.archive.read_bytes())
        for deps in (["no.such.asset"], ["text"]):
            manifest = self.manifest(self.a, [("text", "text.txt", deps)])
            self.run_cooker("--manifest", self.a, manifest, self.archive, success=False)
            self.assertEqual(before, self.archive.read_bytes())
        (self.a / "bad.json").write_bytes(b"{")
        manifest = self.manifest(self.a, [("bad", "bad.json", [])])
        self.run_cooker("--manifest", self.a, manifest, self.archive, success=False)
        self.assertEqual(before, self.archive.read_bytes())
        manifest = self.manifest(self.a, [("optional", "image.bin", [])])
        metadata = json.loads(manifest.read_text(encoding="utf-8"))
        metadata["assets"][0]["required"] = False
        manifest.write_text(json.dumps(metadata), encoding="utf-8")
        (self.a / "image.bin").unlink()
        self.run_cooker("--manifest", self.a, manifest, self.archive, success=False)
        self.assertEqual(before, self.archive.read_bytes())
        (self.a / "large.TXT").write_bytes(b"x" * (1024 * 1024 + 1))
        manifest = self.manifest(self.a, [("large", "large.TXT", [])])
        self.run_cooker("--manifest", self.a, manifest, self.archive, success=False)
        self.assertEqual(before, self.archive.read_bytes())
        self.run_cooker("--verify", self.archive)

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
