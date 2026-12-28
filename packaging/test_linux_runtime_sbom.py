# SPDX-License-Identifier: LGPL-3.0-only
import importlib.util
import json
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import unittest

spec = importlib.util.spec_from_file_location(
    "runtime", Path(__file__).with_name("linux-runtime-sbom.py"))
runtime = importlib.util.module_from_spec(spec)
spec.loader.exec_module(runtime)


class Version:
    architecture = "amd64"
    version = "1:2.3-4"
    def __init__(self, name):
        self.package = SimpleNamespace(name=name)
        self.groups = []
    def get_dependencies(self, *types):
        assert types == ("Depends", "PreDepends")
        return self.groups


def group(*targets):
    return SimpleNamespace(or_dependencies=[
        SimpleNamespace(installed_target_versions=list(targets))])


def record(name):
    return (f"Package: {name}\nStatus: install ok installed\n"
            "Architecture: amd64\nVersion: 1:2.3-4\n"
            "Description: test\n continuation\n\n")


class RuntimeTests(unittest.TestCase):
    def test_closure_with_cycle_and_alternatives(self):
        a, b, c = map(Version, ("a", "b", "c"))
        a.groups = [group(b, c)]
        b.groups = [group(a)]
        self.assertEqual(runtime.installed_closure([a]),
                         {runtime.version_key(v) for v in (a, b, c)})
        c.groups = [group()]
        with self.assertRaises(ValueError):
            runtime.installed_closure([a])

    def test_status_subset(self):
        selected = {("a", "amd64", "1:2.3-4")}
        self.assertEqual(runtime.select_status(record("a") + record("b"), selected),
                         record("a"))
        with self.assertRaises(ValueError):
            runtime.select_status(record("b"), selected)

    def test_verify_and_fail_closed(self):
        with TemporaryDirectory() as directory:
            p = Path(directory)
            (p / "linux-runtime-dpkg-status.txt").write_text(record("a"))
            (p / "linux-runtime-packages.json").write_text(json.dumps({
                "schema": "darkelf-linux-runtime/v1",
                "packages": [{"name": "a", "architecture": "amd64",
                              "version": "1:2.3-4"}]}))
            sbom = p / "sbom.cdx.json"
            component = {"name": "a", "version": "1:2.3-4",
                         "purl": "pkg:deb/ubuntu/a@1%3A2.3-4?arch=amd64"}
            sbom.write_text(json.dumps({"bomFormat": "CycloneDX",
                                         "components": [component]}))
            runtime.verify(p)
            component["purl"] = "pkg:deb/ubuntu/a@1%3A2.3-4?arch=arm64"
            sbom.write_text(json.dumps({"bomFormat": "CycloneDX",
                                         "components": [component]}))
            with self.assertRaises(ValueError):
                runtime.verify(p)


if __name__ == "__main__":
    unittest.main()
