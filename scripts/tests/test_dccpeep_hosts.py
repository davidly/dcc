"""dccpeep gives the same output on every host: no memory errors, any width of long."""
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import platform
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
SOURCES = sorted(str(path) for path in (ROOT / 'src/dccpeep').glob('*.c'))
FIXTURES = sorted((ROOT / 'tests/dccpeep').glob('*.in.mac'))
COMPILER = shutil.which('clang') or shutil.which('gcc')
# Older sanitizer runtimes fail at random under full address randomization.
RUN = ['setarch', platform.machine(), '-R'] if shutil.which('setarch') else []


def fixture_flags(fixture):
    return (['-Os'] if '.os.in.' in fixture.name else
            ['-closed-program'] if '.closed.in.' in fixture.name else [])


@unittest.skipIf(os.name == 'nt' or not COMPILER, 'needs clang or gcc on a Unix host')
class HostIndependenceTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory(prefix='dcc-peep-hosts-')
        self.addCleanup(directory.cleanup)
        self.folder = Path(directory.name)
        (self.folder / 'dcc_version.h').write_text('#define DCC_BUILD_VERSION "test"\n')

    def build(self, name, flags):
        """The built tool, or None where this host cannot build or run it."""
        probe = self.folder / 'probe.c'
        probe.write_text('#include <stdio.h>\nint main(void) { return puts("") < 0; }\n')
        probed = subprocess.run([COMPILER, *flags, str(probe), '-o', str(self.folder / 'probe')],
                                capture_output=True, timeout=60)
        if probed.returncode or subprocess.run([*RUN, str(self.folder / 'probe')],
                                               capture_output=True, timeout=30).returncode:
            return None
        tool = self.folder / name
        subprocess.run([COMPILER, '-O1', '-w', *flags, '-I' + str(self.folder),
                        '-I' + str(ROOT / 'src/dccpeep'), '-I' + str(ROOT / 'src'),
                        *SOURCES, '-o', str(tool)],
                       check=True, capture_output=True, text=True, timeout=300)
        return tool

    def check_fixtures(self, tool):
        def failure(fixture):
            output = self.folder / (tool.name + '-' + fixture.name)
            result = subprocess.run([*RUN, str(tool), *fixture_flags(fixture),
                                     str(fixture), str(output)],
                                    capture_output=True, text=True, timeout=120,
                                    env=dict(os.environ, ASAN_OPTIONS='detect_leaks=0'))
            if result.returncode:
                return fixture.name + ': ' + result.stderr[-2000:]
            expected = fixture.with_name(fixture.name.replace('.in.mac', '.expected.mac'))
            if expected.is_file() and output.read_text() != expected.read_text():
                return fixture.name + ': output differs from ' + expected.name
            return None

        self.assertTrue(FIXTURES)
        with ThreadPoolExecutor(os.cpu_count()) as executor:
            self.assertEqual([], [text for text in executor.map(failure, FIXTURES) if text])

    def test_fixtures_run_without_memory_errors(self):
        tool = self.build('sanitized', ['-fsanitize=address,undefined',
                                        '-fno-sanitize-recover=all'])
        if tool is None:
            self.skipTest('the sanitizers are not available')
        self.check_fixtures(tool)

    def test_fixtures_with_a_32_bit_long(self):
        tool = self.build('narrow', ['-m32'])
        if tool is None:
            self.skipTest('no 32-bit host libraries')
        self.check_fixtures(tool)


if __name__ == '__main__':
    unittest.main()
