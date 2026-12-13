#!/usr/bin/env python3
"""Measure host compile scaling on two shapes from tests/tcapblk.c.

Run after building the native tools. Ratios are diagnostic, with no wall-clock
pass/fail threshold. Startup costs can hide growth for small inputs.
"""
import os
from pathlib import Path
from statistics import median
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
EXE = '.exe' if os.name == 'nt' else ''
PROBES = (
    ('loops', 'for (volatile int i = 0; i < n; ++i) s += i + 1;', 75),
    ('blocks', '{ int v = s; s = v + 1; }', 250),
)


def measure(command):
    samples = []
    for _ in range(3):
        start = time.perf_counter()
        subprocess.run(command, cwd=ROOT, check=True, timeout=120)
        samples.append(time.perf_counter() - start)
    return median(samples)


def main():
    with tempfile.TemporaryDirectory(prefix='dcc-scaling-') as directory:
        work = Path(directory)
        source = work / 'probe.c'
        raw = work / 'raw.mac'
        optimized = work / 'opt.mac'
        print('Median of three runs. Ratios compare adjacent input sizes.')
        print('shape    count   MAC lines       dcc    ratio    dccpeep    ratio')
        for shape, statement, base in PROBES:
            previous = None
            for count in (base, 2 * base, 4 * base):
                source.write_text('int probe(int n) { int s = 0;\n' +
                                  (statement + '\n') * count +
                                  'return s; }\n', encoding='ascii')
                compiler = measure([str(ROOT / ('dcc' + EXE)), '-fstack-check',
                                    str(source), '-o', str(raw)])
                optimizer = measure([str(ROOT / ('dccpeep' + EXE)),
                                     str(raw), str(optimized)])
                lines = len(raw.read_bytes().splitlines())
                cr, pr = ('-', '-') if previous is None else (
                    f'{compiler / previous[0]:.2f}x', f'{optimizer / previous[1]:.2f}x')
                print(f'{shape:7} {count:6} {lines:11} {compiler:8.3f}s {cr:>7} '
                      f'{optimizer:9.3f}s {pr:>7}', flush=True)
                previous = compiler, optimizer


if __name__ == '__main__':
    main()
