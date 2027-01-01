#!/usr/bin/env python3
"""peepsplit.py <cur-repo> <parent-repo> <task> [--extra DIR] [--no-tests] [--peep-only] [--modes "plain: stk:-fstack-check"]
                [--limit S] [--hosts a,b] [--env N=V] [--jobs HOST=N] [--dry-run] [--no-probe] [--selftest]

Does the optimized code differ from the parent's? Compiles tests/*.c and every .c below each --extra DIR with the dcc of
each tree and runs the dccpeep of the same tree on the result, as dccmake does for a program (`-closed-program`, except in
a mode with -c). rgsplit.py compares the output of dcc alone. --peep-only gives both dccpeeps the output of the current
dcc, so that only changes of dccpeep show. Both compilers read the headers of the current tree.
One line per difference, largest growth first:
  DIFF <file> <mode> <parent instructions> -> <cur instructions>
  LABELS <file> <mode>      the code is the same after labels are renumbered and comments dropped (only counted, --all lists)
  RC <file> <mode> <parent rc> -> <cur rc>      one of the two was refused (rc of dcc, or 100 + rc of dccpeep)
  BROKEN <file> <mode> <rc> -> <rc>      no code from either: a crash, a timeout (99) or a refusal by dccpeep
  REFUSED <file> <mode>     dcc rejects the file in both trees (only counted, --all lists)
The diffs are in <cur-repo>/build/peepsplit/<task>/<file>.<mode>.diff (at most 400 lines each).
The files go to every idle host at once, in proportion to the speed measured in earlier runs.
Modes are as in rgsplit.py. Exit 0 and `PEEP PASS` without a DIFF, RC or BROKEN line, else 1 and `PEEP FAIL`; 2 usage error.
Both trees must be built. Typical: peepsplit.py ~/dcc-wt/cur ~/dcc-wt/parent B426 --extra ~/dcc-plan/repro-s6/probes
"""
import argparse
import concurrent.futures
import difflib
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_MODES = 'plain: stk:-fstack-check'
DIFF_LINES = 400
LABEL = re.compile(r'\bL[A-Za-z_]*[0-9]+\b')


def code_lines(text):
    """The lines without comments and blank lines, labels numbered in the order of their first use."""
    names = {}
    lines = []
    for line in text.splitlines():
        code = line if '\'' in line or '"' in line else line.partition(';')[0]
        code = code.strip()
        if code:
            lines.append(LABEL.sub(lambda m: names.setdefault(m.group(), 'L%d' % len(names)), code))
    return lines


def instructions(lines):
    return sum(not line.endswith(':') for line in lines)


def compare(parent, cur):
    """None if equal but for the version line, else (kind, parent instructions, cur instructions, diff lines)."""
    plain = lambda text: [l for l in text.splitlines() if not l.startswith('; built with')]
    old, new = plain(parent), plain(cur)
    if old == new:
        return None
    a, b = code_lines(parent), code_lines(cur)
    diff = list(difflib.unified_diff(old, new, 'parent', 'cur', lineterm='', n=6))
    return 'LABELS' if a == b else 'DIFF', instructions(a), instructions(b), diff[:DIFF_LINES]


def build(dcc_tree, peep_tree, include, path, options, env, base, timeout):
    """(rc, optimized text) of one program."""
    run = lambda argv: subprocess.run(argv, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                                      timeout=timeout).returncode
    raw, out = base + '.mac', base + '.opt'
    try:
        rc = run([dcc_tree + '/dcc', '-I' + include, '-I' + os.path.dirname(path)] + options + [path, '-o', raw])
        if rc:
            return rc, ''
        closed = [] if '-c' in options else ['-closed-program']
        rc = run([peep_tree + '/dccpeep'] + closed + [raw, out])
        if rc:
            return 100 + rc, ''
        with open(out, errors='replace') as handle:
            return 0, handle.read()
    except subprocess.TimeoutExpired:
        return 99, ''


def task(args, path, mode, work, index):
    import rgsplit
    _, options, pairs = rgsplit.parse_mode(mode)
    options = [options] if options else []
    env = dict(os.environ, **dict(p.split('=', 1) for p in args.env), **dict(pairs))
    results = []
    for name, tree in (('p', args.parent), ('c', args.cur)):
        base = '%s/%d%s' % (work, index, name)
        results.append(build(args.cur if args.peep_only else tree, tree, args.cur, path, options, env, base, args.timeout))
        for suffix in ('.mac', '.opt'):
            if os.path.exists(base + suffix):
                os.remove(base + suffix)
    (old_rc, old), (new_rc, new) = results
    if old_rc != new_rc:
        return ('RC', old_rc, new_rc, [])
    return ('REFUSED' if old_rc == 1 else 'BROKEN', old_rc, new_rc, []) if old_rc else compare(old, new)


def worker(args):
    import splitlib
    with open(args.list) as handle:
        files = [line.rstrip('\n') for line in handle if line.strip()]
    work = tempfile.mkdtemp(prefix='peepsplit-', dir=os.path.dirname(args.list))
    try:
        jobs = [(f, m) for f in files for m in args.modes.split()]
        with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
            futures = [pool.submit(task, args, f, m, work, i) for i, (f, m) in enumerate(jobs)]
            for (path, mode), future in zip(jobs, futures):
                found = future.result()
                if found:
                    kind, old, new, diff = found
                    print('%s\t%s\t%s\t%d\t%d' % (kind, path, mode.partition(':')[0], old, new))
                    for line in diff:
                        print('|' + line)
        print('COUNT\t%d' % len(jobs))
        splitlib.work_done()
    finally:
        shutil.rmtree(work, ignore_errors=True)
    return 0


def parse_log(text):
    """([[kind, file, mode, parent number, cur number, diff lines]], compiles)."""
    found, count = [], 0
    for line in text.splitlines():
        parts = line.split('\t')
        if line.startswith('|') and found:
            found[-1][5].append(line[1:])
        elif parts[0] in ('DIFF', 'LABELS', 'RC', 'REFUSED', 'BROKEN') and len(parts) == 5:
            found.append([parts[0], parts[1], parts[2], int(parts[3]), int(parts[4]), []])
        elif parts[0] == 'COUNT':
            count += int(parts[1])
    return found, count


def selftest():
    bad = []

    def check(name, got, want):
        if got != want:
            bad.append('%s: got %r want %r' % (name, got, want))

    base = '; built with dcc 1\n_f:\n\tld hl,1 ; peep: x\n\tjp L12\nL12:\n\tret\n'
    check('version', compare(base, base.replace('dcc 1', 'dcc 2')), None)
    check('labels', compare(base, base.replace('L12', 'Lskrl_9'))[0], 'LABELS')
    check('comment', compare(base, base.replace('peep: x', 'peep: y'))[0], 'LABELS')
    check('code', compare(base, base.replace('\tret\n', '\tinc hl\n\tret\n'))[:3], ('DIFF', 3, 4))
    two = '\tjp L1\nL1:\n\tjp L2\nL2:\n'
    check('swapped targets', compare(two, '\tjp L2\nL1:\n\tjp L1\nL2:\n')[0], 'DIFF')
    check('semicolon in text', code_lines("\tdb ';'\n"), ["db ';'"])
    check('log', parse_log('DIFF\ta.c\tplain\t3\t4\n|+x\nRC\tb.c\tplain\t0\t1\nCOUNT\t7\ndone\n'),
          ([['DIFF', 'a.c', 'plain', 3, 4, ['+x']], ['RC', 'b.c', 'plain', 0, 1, []]], 7))
    with tempfile.TemporaryDirectory() as root:
        os.mkdir(root + '/t')
        for rc, kind in ((1, 'REFUSED'), (139, 'BROKEN')):
            with open(root + '/t/dcc', 'w') as handle:
                handle.write('#!/bin/sh\nexit %d\n' % rc)
            os.chmod(root + '/t/dcc', 0o755)
            args = argparse.Namespace(cur=root + '/t', parent=root + '/t', env=[], peep_only=False, timeout=10)
            check('rc %d in both' % rc, task(args, 'x.c', 'plain:', root, 0), (kind, rc, rc, []))
    for line in bad:
        print('SELFTEST FAIL', line)
    print('SELFTEST %s' % ('FAIL' if bad else 'PASS'))
    return bool(bad)


def main():
    if '--selftest' in sys.argv:
        return selftest()
    if '--worker' in sys.argv:
        parser = argparse.ArgumentParser()
        for name in ('list', 'cur', 'parent', 'modes'):
            parser.add_argument('--' + name, required=True)
        parser.add_argument('--jobs', type=int, required=True)
        parser.add_argument('--timeout', type=int, required=True)
        parser.add_argument('--env', action='append', default=[])
        parser.add_argument('--worker', action='store_true')
        parser.add_argument('--peep-only', action='store_true')
        return worker(parser.parse_args())
    import rgsplit
    import splitlib
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('cur')
    parser.add_argument('parent')
    parser.add_argument('task')
    splitlib.add_common_args(parser)
    parser.add_argument('--no-tests', action='store_true', help='only the --extra directories')
    parser.add_argument('--peep-only', action='store_true', help='both dccpeeps read the output of the current dcc')
    parser.add_argument('--modes', default=DEFAULT_MODES, help='tag:option[@NAME=V,..] words (default: %(default)s)')
    parser.add_argument('--all', action='store_true', help='list the LABELS and REFUSED lines too')
    parser.add_argument('--timeout', type=int, default=120, help='seconds per dcc or dccpeep run (default 120)')
    parser.add_argument('--limit', type=int, default=1800, help='seconds for the share of one host (default 1800)')
    args = parser.parse_args()
    extras = splitlib.check_common(parser, args)
    try:
        tags = [rgsplit.parse_mode(m)[0] for m in args.modes.split()]
    except ValueError as exc:
        parser.error(str(exc))
    if not tags or len(set(tags)) != len(tags):
        parser.error('--modes wants distinct tag:option words')
    cur, par = os.path.realpath(args.cur), os.path.realpath(args.parent)
    files = splitlib.c_files(extras)
    if not args.no_tests:
        files += sorted(os.path.join(cur, 'tests', n) for n in os.listdir(os.path.join(cur, 'tests')) if n.endswith('.c'))
    if not files:
        parser.error('no .c files found')
    confs, claims = splitlib.select_hosts(parser, args)   # claims: held until exit
    shares = splitlib.split_files(files, confs, 'PEEP', cur)[0]
    scripts = [os.path.join(HERE, n) for n in ('peepsplit.py', 'rgsplit.py', 'splitlib.py', 'fuzzsplit.py')]
    hosts = [splitlib.SplitHost(c, cur, args.task, 'peep', {'cur': cur, 'parent': par}, scripts, extras) for c in confs]
    for host, share in zip(hosts, shares):
        host.files = share
    print('PEEP: %d files x %d modes; ' % (len(files), len(tags)) + ' '.join(
        '%s %d' % (h.name, len(h.files)) for h in hosts), flush=True)
    if args.dry_run:
        return 0

    def command(host):
        host.write_list(host.root + '/peep.list', ''.join(host.hostpath(f) + '\n' for f in host.files))
        return 'python3 %s --worker --list %s/peep.list --cur %s --parent %s --modes %s --jobs %d --timeout %d%s%s' % (
            host.script(scripts[0]), host.root, host.tree('cur'), host.tree('parent'), splitlib.shell_quote(args.modes),
            host.jobs, args.timeout, ' --peep-only' if args.peep_only else '', ''.join(' --env ' + p for p in args.env))

    good = splitlib.run_workers(hosts, command, args.limit)
    found, count = [], 0
    for host in hosts:
        part, number = parse_log((host.result or {'text': ''})['text'])
        found += part
        count += number
    if not good or count != len(files) * len(tags):
        print('PEEP FAIL: host errors, %d of %d compiles done; the scratch directories are kept' % (
            count, len(files) * len(tags)))
        return 1
    if not extras and not args.no_tests and args.modes == DEFAULT_MODES:
        splitlib.learn('PEEP', hosts)
    for host in hosts:
        host.cleanup()
    folder = os.path.join(cur, 'build', 'peepsplit', args.task)
    shutil.rmtree(folder, ignore_errors=True)
    os.makedirs(folder)
    for kind, path, mode, old, new, diff in sorted(found, key=lambda f: (f[0], f[3] - f[4], f[1])):
        name = os.path.relpath(path, cur) if path.startswith(cur + '/') else path
        if kind not in ('LABELS', 'REFUSED'):
            print('%s %s %s %d -> %d' % (kind, name, mode, old, new))
        elif args.all:
            print('%s %s %s' % (kind, name, mode))
        if diff:
            with open(os.path.join(folder, '%s.%s.diff' % (re.sub(r'[^A-Za-z0-9_.-]', '_', name.strip('/')), mode)), 'w') as out:
                out.write('\n'.join(diff) + '\n')
    number = lambda kind: sum(f[0] == kind for f in found)
    compared = count - number('RC') - number('REFUSED') - number('BROKEN')
    bad = number('DIFF') + number('RC') + number('BROKEN') + (not compared)
    print('PEEP %s: %d of %d compiles compared, %d differ, %d accepted by one only, %d broken, %d refused by both, '
          '%d differ in labels or comments (diffs: %s)' % (
              'FAIL' if bad else 'PASS', compared, count, number('DIFF'), number('RC'), number('BROKEN'), number('REFUSED'),
              number('LABELS'), folder))
    return bool(bad)


if __name__ == '__main__':
    sys.exit(main())
