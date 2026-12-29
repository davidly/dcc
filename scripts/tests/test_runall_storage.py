"""Low-memory hosts must not fill tmpfs during a full test pass."""
import argparse
import json
import os
import signal
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

from scripts import runall


class BuildStorageTests(unittest.TestCase):
    def test_storage_selection(self):
        gib = 1024 ** 3
        cases = [
            ("large host", "linux", False, True, 16, 8, 8, True),
            ("Pi 4", "linux", False, True, 4, 3, 2, False),
            ("8 GiB Pi with reserved RAM", "linux", False, True, 7.9, 6, 4, False),
            ("busy host", "linux", False, True, 16, 3, 8, False),
            ("small tmpfs", "linux", False, True, 16, 8, 2, False),
            ("explicit disk", "linux", True, True, 16, 8, 8, False),
            ("unwritable", "linux", False, False, 16, 8, 8, False),
            ("Windows", "win32", False, True, 16, 8, 8, False),
            ("macOS", "darwin", False, True, 16, 8, 8, False),
        ]
        for name, platform, disabled, writable, total, available, free, use_tmpfs in cases:
            with self.subTest(name=name), \
                 patch.object(runall.sys, "platform", platform), \
                 patch.object(runall.os, "access", return_value=writable), \
                 patch.object(Path, "read_text", return_value=
                              "MemTotal: %d kB\nMemAvailable: %d kB\n" %
                              (total * gib / 1024, available * gib / 1024)), \
                 patch.object(runall.shutil, "disk_usage", return_value=SimpleNamespace(free=free * gib)):
                expected = Path("/dev/shm/dcc-runall") if use_tmpfs else runall.ROOT / "custom-build"
                self.assertEqual(runall.select_build_base("custom-build", disabled), expected)

    def test_unavailable_memory_information_uses_disk(self):
        with patch.object(runall.sys, "platform", "linux"), \
             patch.object(runall.os, "access", return_value=True), \
             patch.object(Path, "read_text", side_effect=OSError("unavailable")):
            self.assertEqual(runall.select_build_base("build", False), runall.ROOT / "build")

    def test_a1_timeout_override(self):
        apps = json.loads((runall.ROOT / "tests/_test_overrides.json").read_text())["apps"]
        override = next(app for app in apps if app["name"] == "a1")
        for configured, expected in ((60, 300), (600, 600), (0, 0)):
            self.assertEqual(runall.app_timeout_args(argparse.Namespace(timeout=configured), override).timeout,
                             expected)

    @unittest.skipIf(os.name == "nt", "a terminated process gets no signal on Windows")
    def test_stopped_run_ends_its_commands_and_removes_its_folder(self):
        with tempfile.TemporaryDirectory(prefix="dcc-runall-stop-") as name:
            base = Path(name)
            # The command starts a child of its own, which must end as well.
            program = """
import sys
from pathlib import Path
from scripts import runall
base = Path(sys.argv[1])
def job(*_):
    folder = next(base.glob("run-*"))
    (folder / "big").write_text("x")
    runall.run(["sh", "-c", "sleep 60 & echo $! > pid.tmp; mv pid.tmp pid; wait"], base, 0)
    return runall.Result("job", True, 0, [])
runall.app_job = job
sys.argv = ["runall", "--no-ram-disk", "--no-perf-check", "--apps", "tptrlstp,tsizupd",
            "--throttle-limit", "1", "--build-dir", str(base)]
raise SystemExit(runall.cli())
"""
            process = subprocess.Popen([sys.executable, "-c", program, name], cwd=runall.ROOT,
                                       stdout=subprocess.DEVNULL)
            try:
                deadline = time.monotonic() + 30
                while not (base / "pid").exists() and time.monotonic() < deadline:
                    self.assertIsNone(process.poll(), "the run ended early")
                    time.sleep(.01)
                child = int((base / "pid").read_text())
                self.assertEqual(len(list(base.glob("run-*/big"))), 1)
                process.send_signal(signal.SIGTERM)
                self.assertEqual(process.wait(timeout=20), 128 + signal.SIGTERM)
            finally:
                process.kill()
                process.wait()
            self.assertEqual(list(base.glob("run-*")), [])
            deadline = time.monotonic() + 10
            while time.monotonic() < deadline:
                try:
                    os.kill(child, 0)
                except ProcessLookupError:
                    break
                # A killed orphan can stay a zombie where nothing reaps it.
                state = subprocess.run(["ps", "-o", "stat=", "-p", str(child)],
                                       capture_output=True, text=True).stdout.strip()
                if state.startswith("Z"):
                    break
                time.sleep(.02)
            else:
                self.fail("a descendant of the stopped command is still running")


if __name__ == "__main__":
    unittest.main()
