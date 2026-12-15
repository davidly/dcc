#!/usr/bin/env python3
"""Line-based delta reducer: keeps a candidate while `dcc` output differs between
DCC_S2E2_SUP='' and DCC_S2E2_SUP=<letter> and the candidate still compiles with clang.
usage: reduce.py in.c out.c letter"""
import os, subprocess, sys

WT = '/home/dave/dcc-wt/s2e2-sup'
src, dst, letter = sys.argv[1:4]
src, dst = os.path.abspath(src), os.path.abspath(dst)
lines = open(src).read().split('\n')
tmp = dst + '.try.c'


def run(path, sup):
    env = dict(os.environ)
    env['DCC_S2E2_SUP'] = sup
    r = subprocess.run([WT + '/dcc', path, '-o', path + '.mac'], env=env, capture_output=True, text=True, cwd=WT)
    return r.returncode, (open(path + '.mac').read() if r.returncode == 0 else '')


def interesting(ls):
    open(tmp, 'w').write('\n'.join(ls))
    if os.environ.get('NOCLANG') is None:
        c = subprocess.run(['clang', '-std=gnu99', '-w', '-fsyntax-only', '-Werror=return-type',
                            '-Werror=implicit-function-declaration', tmp], capture_output=True)
        if c.returncode != 0:
            return False
    a = run(tmp, '')
    b = run(tmp, letter)
    if os.environ.get('MODE') == 'rc':
        return a[0] != 0 and b[0] == 0
    return a[0] == 0 and b[0] == 0 and a[1] != b[1]


assert interesting(lines)
size = max(len(lines) // 2, 1)
while size >= 1:
    i = 0
    changed = False
    while i < len(lines):
        cand = lines[:i] + lines[i + size:]
        if interesting(cand):
            lines = cand
            changed = True
        else:
            i += size
    if not changed or size == 1:
        size //= 2
        if size == 0:
            break
open(dst, 'w').write('\n'.join(lines))
print(len(lines), 'lines')
