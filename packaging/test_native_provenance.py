# SPDX-License-Identifier: LGPL-3.0-only
import importlib.util
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

spec = importlib.util.spec_from_file_location(
    "native_provenance", Path(__file__).with_name("native-provenance.py"))
native = importlib.util.module_from_spec(spec)
spec.loader.exec_module(native)


class NativeTests(unittest.TestCase):
    def test_pe_detection(self):
        with TemporaryDirectory() as d:
            p = Path(d) / "library.dll"
            p.write_bytes(b"MZ" + bytes(58) + (64).to_bytes(4, "little") + b"PE\0\0")
            self.assertTrue(native.native(p, "windows"))
            p.write_bytes(b"MZ")
            self.assertFalse(native.native(p, "windows"))

    def test_matches_and_conflicts(self):
        with TemporaryDirectory() as d:
            paths = [Path(d) / name for name in ("target", "one", "two")]
            for p in paths:
                p.write_bytes(b"same")
            info = {"name": "foo", "version": "1", "ecosystem": "alpm"}
            candidate = (paths[1], info, Path(d), [])
            match, reason = native.choose(paths[0], [candidate], "windows")
            self.assertEqual(match[-1], "sha256-equal")
            self.assertIsNone(reason)
            other = (paths[2], dict(info, name="bar"), Path(d), [])
            self.assertEqual(native.choose(paths[0], [candidate, other], "windows")[1],
                             "ambiguous-package-ownership")
            paths[1].write_bytes(b"patched")
            self.assertEqual(native.choose(paths[0], [candidate], "windows")[1],
                             "no-matching-installed-binary")

    def test_uuid_mapping(self):
        with TemporaryDirectory() as d:
            a, b = Path(d) / "a", Path(d) / "b"
            a.write_bytes(b"original")
            b.write_bytes(b"relocated")
            with patch.object(native, "uuids", return_value=frozenset({("abc", "arm64")})):
                self.assertEqual(native.compare(a, b, "macos"), "same-macho-uuid-and-architecture")
                self.assertIsNone(native.compare(a, b, "windows"))

    def test_package_metadata(self):
        with TemporaryDirectory() as d:
            p = Path(d) / "desc"
            p.write_text("%NAME%\nfoo\n\n%VERSION%\n2.3-1\n\n%LICENSE%\nBSD\nMIT\n")
            self.assertEqual(native.pacman_fields(p)["LICENSE"], ["BSD", "MIT"])
            with self.assertRaises(ValueError):
                native.safe_relative("ucrt64/../escape")


if __name__ == "__main__":
    unittest.main()
