#!/usr/bin/env python3
"""Exercise actual git-apply compatibility and compiler/source rejection paths."""
from pathlib import Path
import os
import runpy
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


def run(*args, cwd=ROOT):
    env = None
    if args[:2] == ("git", "apply"):
        # TMPDIR can be below the checkout. Git would otherwise discover
        # the outer repository and silently skip paths outside its prefix.
        env = dict(os.environ, GIT_CEILING_DIRECTORIES=str(cwd.resolve().parent))
    return subprocess.run(args, cwd=cwd, env=env, capture_output=True, check=False)


class LinuxTools(unittest.TestCase):
    def test_overlay_round_trip(self):
        with tempfile.TemporaryDirectory() as directory:
            scratch = Path(directory)
            first, second = scratch / "a.patch", scratch / "b.patch"
            for patch in (first, second):
                result = run(sys.executable, "linux/scripts/generate-patch.py", "-o", str(patch))
                self.assertEqual(result.returncode, 0, result.stderr.decode())
            self.assertEqual(first.read_bytes(), second.read_bytes())
            target = scratch / "target"
            target.mkdir()
            result = run("git", "apply", "--check", str(first), cwd=target)
            self.assertEqual(result.returncode, 0, result.stderr.decode())
            result = run("git", "apply", "--whitespace=nowarn", str(first), cwd=target)
            self.assertEqual(result.returncode, 0, result.stderr.decode())
            for source in (ROOT / "linux/arch/k3").rglob("*"):
                if source.is_file() and "__pycache__" not in source.parts:
                    destination = target / source.relative_to(ROOT / "linux")
                    self.assertEqual(destination.read_bytes(), source.read_bytes(), str(source))
                    self.assertEqual(bool(destination.stat().st_mode & 0o111),
                                     bool(source.stat().st_mode & 0o111), str(source))

    def test_patch_preserves_lf_records_and_final_line(self):
        exporter = runpy.run_path(str(ROOT / "linux/scripts/generate-patch.py"))
        with tempfile.TemporaryDirectory() as directory:
            scratch = Path(directory)
            fixtures = {"empty": b"", "no-final-lf": b"hello", "crlf": b"a\r\nb\r\n",
                        "unicode": "first\u2028second\nlast".encode()}
            patch = scratch / "fixtures.patch"
            patch.write_text("".join(exporter["added_file"](name, data, False)
                                     for name, data in fixtures.items()))
            result = run("git", "apply", "--whitespace=nowarn", str(patch), cwd=scratch)
            self.assertEqual(result.returncode, 0, result.stderr.decode())
            for name, data in fixtures.items():
                self.assertEqual((scratch / name).read_bytes(), data)

    def test_host_compiler_cannot_masquerade_as_k3(self):
        for options in ([], ["-D__K3__"]):
            result = run("sh", "linux/arch/k3/scripts/check-toolchain.sh", "cc", *options)
            self.assertEqual(result.returncode, 1)
            self.assertIn(b"unsupported compiler target", result.stderr)

    def test_native_prepare_does_not_overwrite_existing_workdir(self):
        with tempfile.TemporaryDirectory() as directory:
            scratch=Path(directory);source=scratch/'source';work=scratch/'existing'
            (source/'init').mkdir(parents=True);(source/'kernel').mkdir()
            (source/'init/main.c').write_text('');(source/'kernel/fork.c').write_text('')
            work.mkdir();report=work/'report.json';report.write_text('preserved')
            result=run(sys.executable,'linux/scripts/probe-native-prepare.py',
                       '--upstream',str(source),'--workdir',str(work))
            self.assertNotEqual(result.returncode,0)
            self.assertEqual(report.read_text(),'preserved')
            self.assertEqual(list(work.iterdir()),[report])

    def test_wrong_archive_is_rejected_before_writes(self):
        with tempfile.TemporaryDirectory() as directory:
            scratch = Path(directory)
            archive = scratch / "wrong.tar.xz"
            archive.write_bytes(b"not the pinned Linux source")
            output = scratch / "must-not-exist"
            result = run(sys.executable, "linux/scripts/probe-upstream.py", "--archive",
                         str(archive), "--workdir", str(output))
            self.assertNotEqual(result.returncode, 0)
            self.assertIn(b"SHA-256 differs", result.stderr)
            self.assertFalse(output.exists())


if __name__ == "__main__":
    unittest.main(verbosity=2)
