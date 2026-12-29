#!/usr/bin/env python3
"""Measure host compile scaling on repeated blocks, loops, stores and pointer expressions.

Run after building the native tools. Ratios are diagnostic, with no wall-clock
pass/fail threshold. Startup costs can hide growth for small inputs.
"""
import os
import re
from pathlib import Path
from statistics import median
import subprocess
import tempfile
import threading
import time

ROOT = Path(__file__).resolve().parents[1]
EXE = '.exe' if os.name == 'nt' else ''
PROBES = (
    ('loops', 'for (volatile int i = 0; i < n; ++i) s += i + 1;', 75),
    ('blocks', '{ int v = s; s = v + 1; }', 250),
    # Lowering asks for the type of each updated or compared value.
    ('updates', '++s; if (s != 0) switch (n) { case 1: s--; }', 100),
)


def workloads():
    for name, statement, base in PROBES:
        yield name, [(count, 'int probe(int n) { int s = 0;\n' +
                      (statement + '\n') * count + 'return s; }\n')
                     for count in (base, 2 * base, 4 * base)]

    # Many named values of one block reach the regional register plan.
    yield 'locals', [(count, 'int probe(int n) { int s = 0; {\n' +
                      ''.join(f'int v{i} = n * {i + 2} + 1;\n' for i in range(count)) +
                      ''.join(f's += v{i};\n' for i in range(count)) + '}\nreturn s; }\n')
                     for count in (30, 60, 120)]

    # Every plain int gets a narrowing look-ahead over the rest of the block,
    # which binds the later declarations. The first use comes after them all.
    yield 'lookahead', [(count, 'int g(int);\nint probe(void) {\n' +
                         ''.join(f'int v{i};\n' for i in range(count)) +
                         ''.join(f'v{i} = g(v{i * 7 % count});\n' for i in range(count)) +
                         'return v0; }\n')
                        for count in (50, 100, 200)]

    # Each group recomputes a nested indexed address for several field stores.
    # Updating the index array between groups prevents reuse across groups.
    yield 'indexcse', [(count, 'struct Cell { char a,b,c,d; };\n'
                       'static struct Cell cells[8][72];\n'
                       'static int indices[8];\n'
                       'void probe(int n, int v) {\n' +
                       ('cells[n][indices[n]].a = v;\n'
                        'cells[n][indices[n]].b = v;\n'
                        'cells[n][indices[n]].c = v;\n'
                        'cells[n][indices[n]].d = v;\n'
                        '++indices[n];\n') * count + '}\n')
                      for count in (6, 12, 24)]

    # Repeated independent field-store runs exercise HL cursor forwarding
    # and the batched optimizer edits across an increasing assembly file.
    cursor_header = ('struct Record { char a,b,c,d,pad[12]; };\n'
                     'static struct Record records[8][72];\n'
                     'static int counts[8];\n')
    cursor_body = ('if (counts[n] == 72) return;\n'
                   'records[n][counts[n]].a = v;\n'
                   'records[n][counts[n]].b = w;\n'
                   'records[n][counts[n]].c = 0;\n'
                   'records[n][counts[n]].d = 0;\n'
                   '++counts[n];\n}\n')
    yield 'cursor', [(count, cursor_header + ''.join(
        f'void probe{i}(int n, int v, int w) {{\n' + cursor_body
        for i in range(count))) for count in (6, 12, 24)]

    # Pointer comparisons and steps ask for the type of their operands.
    yield 'pointers', [(count, 'int probe(int *p, int n) {\n' +
                        'if (p != 0) p += n;\n' * count + 'return *p; }\n')
                       for count in (150, 300, 600)]

    # Vary only the repeated body. Keep declarations, setup and final
    # consumers constant so all sizes exercise the same lowering paths.
    for name, pattern in (
        ('tbigfunc', r'^    STEP\(\d+,.*\n'),
        ('tptrrhs', r'^    r[icl] = .*\n    check_\w+\("[icl]m?\d{3}",.*\n'),
    ):
        text = (ROOT / 'tests' / (name + '.c')).read_text(encoding='utf-8')
        matches = list(re.finditer(pattern, text, re.MULTILINE))
        if len(matches) < 4:
            raise RuntimeError(f'{name} repeated statements no longer match')
        sizes = (len(matches) // 4, len(matches) // 2, len(matches))
        yield name, [(n, text[:matches[n - 1].end()] + text[matches[-1].end():])
                     for n in sizes]


def measure(command):
    samples = []
    for _ in range(3):
        start = time.perf_counter()
        process = subprocess.Popen(command, cwd=ROOT)
        # wait(timeout=...) polls with pauses of up to 50 ms, which is longer
        # than most of these runs. Block instead, and let a timer do the kill.
        timer = threading.Timer(120, process.kill)
        timer.start()
        try:
            status = process.wait()
            samples.append(time.perf_counter() - start)
        finally:
            timer.cancel()
            if process.poll() is None:
                process.kill()
        if status:
            raise subprocess.CalledProcessError(status, command)
    return median(samples)


def main():
    with tempfile.TemporaryDirectory(prefix='dcc-scaling-') as directory:
        work = Path(directory)
        source = work / 'probe.c'
        raw = work / 'raw.mac'
        optimized = work / 'opt.mac'
        print('Median of three runs. Ratios compare adjacent input sizes.')
        print('shape     count   MAC lines       dcc    ratio    dccpeep    ratio')
        for shape, samples in workloads():
            previous = None
            for count, text in samples:
                source.write_text(text, encoding='utf-8')
                compiler = measure([str(ROOT / ('dcc' + EXE)), '-fstack-check',
                                    str(source), '-o', str(raw)])
                optimizer = measure([str(ROOT / ('dccpeep' + EXE)),
                                     str(raw), str(optimized)])
                lines = len(raw.read_bytes().splitlines())
                cr, pr = ('-', '-') if previous is None else (
                    f'{compiler / previous[0]:.2f}x', f'{optimizer / previous[1]:.2f}x')
                print(f'{shape:8} {count:6} {lines:11} {compiler:8.3f}s {cr:>7} '
                      f'{optimizer:9.3f}s {pr:>7}', flush=True)
                previous = compiler, optimizer


if __name__ == '__main__':
    main()
