"""Required MIR diagnostics must survive suppressed parser probes."""

import argparse
import importlib.util
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest import mock


ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location("run_known_bugs", ROOT / "scripts/run-known-bugs.py")
KNOWN_BUGS = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(KNOWN_BUGS)


class DiagnosticVerdictTests(unittest.TestCase):
    def test_diagnostic_verdict_requires_failure_and_matching_message(self):
        with tempfile.TemporaryDirectory(dir=ROOT / "build", prefix="diagnostic-verdict-") as directory:
            path = Path(directory)
            source = path / "probe.c"
            source.write_text("/*\n * DCC-EXPECT-ERROR: MIR emission is required\n */\n")
            args = argparse.Namespace(dcc=None, emulator="ntvcm", timeout=3)
            for peep in (False, True):
                for status, message, expected in (
                    (1, "dcc: fatal: MIR emission is required", "pass"),
                    (0, "dcc: fatal: MIR emission is required", "missing"),
                    (1, "dcc: fatal: unrelated failure", "missing"),
                    (1, "source text: MIR emission is required\n"
                        "dcc: fatal: unrelated failure", "missing"),
                    (1, "probe.c:1: error DCC-E1002: unsupported expression near "
                        "'MIR emission is required'", "missing"),
                    (1, "; MIR emission is required\ndcc: fatal: unrelated failure", "missing"),
                    (1, "probe.c:1: error DCC-E1002: MIR emission is required near 'x'", "pass"),
                ):
                    with self.subTest(peep=peep, status=status, message=message):
                        result = subprocess.CompletedProcess([], status, "", message)
                        with mock.patch.object(KNOWN_BUGS.subprocess, "run", return_value=result):
                            verdict = KNOWN_BUGS.dcc_verdict(source, path, peep, "", args)
                        self.assertTrue(verdict.startswith(expected), verdict)
