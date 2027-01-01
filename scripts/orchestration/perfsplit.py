#!/usr/bin/env python3
"""perfsplit.py <cur-repo> <parent-repo> <task> [--apps a,b] [--apply] [--limit S] [--keep]
                [--hosts a,b] [--jobs HOST=N] [--dry-run] [--no-probe] [--selftest]

Which performance rows does a change move? Runs scripts/runall.py --mode full over the suite in both trees and compares
the four numbers of each app (cycles and bytes, with and without dccpeep). The apps are split over all idle hosts, in
proportion to the speed measured in earlier runs, but both trees of one app always run on the same host, from directories whose names have the same length, because some rows
depend on the host, the directory or the date. tests/perf_baselines.csv is only read, unless --apply is given.
One line per app that differs, numbers in the order peep cycles, nopeep cycles, peep bytes, nopeep bytes:
  UP <app> <before> -> <cur>     a number rises over the parent, or over the row checked in for the current tree
  down <app> <differences>       none rises
  new <app> <numbers>            the parent has no such test
  ENV, ENV-UP <app> ...          none rises, one rises, but the parent's own numbers are not those of its checked-in
                                 row: the test depends on the environment, or the row is out of date; look yourself
  ignored <app> ...              perf_ignore in tests/_test_overrides.json
  FAILED <tree> <app>            no numbers, because the test failed
--apply writes to <cur-repo>/tests/perf_baselines.csv: a row is lowered if no number is above the checked-in one and one
is below it, and rows of new tests are added. ENV, UP and ignored rows are never written.
Exit 0 and `PERF PASS` if no row is UP, ENV-UP or FAILED, else 1 and `PERF FAIL`; 2 usage error.
Logs: <cur-repo>/build/perfsplit/. Typical: perfsplit.py ~/dcc-wt/cur ~/dcc-wt/parent B426
"""
import argparse
import concurrent.futures
import csv
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

import perf_rows

HERE = os.path.dirname(os.path.abspath(__file__))
BUILD_COST = 3e9   # the two builds of a test take about as long as the emulation of this many cycles
TREES = ('cur', 'par')   # names of equal length: the directory is part of some results


def measure(tree, apps, jobs, timeout):
    """Run the suite in a tree; (rc, text): one ROW line per app with numbers and the FAIL lines of runall.py."""
    name = os.path.basename(tree)
    rows = os.path.join(tree, 'build', 'perfsplit.csv')
    if os.path.exists(rows):
        os.remove(rows)
    proc = subprocess.run([sys.executable, 'scripts/runall.py', '--mode', 'full', '--timeout', str(timeout), '--color', 'never',
                           '--throttle-limit', str(jobs), '--update-perf-baseline', '--perf-baseline-file', rows,
                           '--apps', ','.join(apps)], cwd=tree, capture_output=True, text=True, errors='replace')
    lines = []
    for line in proc.stdout.splitlines():
        if re.match(r'\s*(FAIL|ERROR)', line) or 'SUCCESS' in line:
            lines.append('LOG\t%s\t%s' % (name, line.strip()[:200]))
    if not os.path.exists(rows):
        return 1, proc.stdout[-1500:] + proc.stderr[-1500:]
    with open(rows) as handle:
        for app, numbers in perf_rows.load(handle.read()).items():
            if app != 'app':
                lines.append('ROW\t%s\t%s\t%s' % (name, app, ','.join(numbers)))
    return 0, '\n'.join(lines)


def worker(args):
    import splitlib
    with open(args.list) as handle:
        apps = [line.strip() for line in handle if line.strip()]

    def half(name):
        tree = os.path.join(args.root, name)
        present = [a for a in apps if os.path.exists('%s/tests/%s.c' % (tree, a))]
        return measure(tree, present, args.jobs, args.timeout) if present else (0, '')

    # both trees at once, so that no core waits for the last test of the first tree
    with concurrent.futures.ThreadPoolExecutor(len(TREES)) as pool:
        results = list(pool.map(half, TREES))
    for _, text in results:
        print(text)
    if any(rc for rc, _ in results):
        return 1
    splitlib.work_done()
    return 0


def numbers_of(row):
    return [int(n) for n in row] if row and len(row) == 4 and all(n.isdigit() for n in row) else None


def above(new, old):
    return any(n > o for n, o in zip(new, old))


def classify(apps, cur, par, checked, cur_checked, ignored, in_parent):
    """[(kind, app, parent numbers, cur numbers)] for the apps that differ. checked, cur_checked: the rows
    checked in for the two trees. A rise over the parent's run or over the current tree's own row counts."""
    found = []
    for app in apps:
        new, old = numbers_of(cur.get(app)), numbers_of(par.get(app))
        if new is None or (old is None and app in in_parent):
            found.append(('FAILED', app, old, new))
        elif app in ignored:
            if new != old:
                found.append(('ignored', app, old, new))
        else:
            own = numbers_of(cur_checked.get(app))
            if any(n > o for row in (old, own) if row for n, o in zip(new, row)):
                sound = old is None or numbers_of(checked.get(app)) == old
                found.append(('UP' if sound else 'ENV-UP', app, old if old and above(new, old) else own, new))
            elif old is None:
                found.append(('new', app, None, new))
            elif new != old:
                found.append(('down' if numbers_of(checked.get(app)) == old else 'ENV', app, old, new))
    return found


def apply_rows(text, found, cur_checked):
    """(new CSV text, lowered apps, added apps). Only rows whose comparison is sound are touched."""
    rows = cur_checked
    lowered, added, fresh = [], [], {}
    for kind, app, _, new in found:
        before = numbers_of(rows.get(app))
        if kind == 'new' and before is None:
            added.append(app)
        elif kind in ('down', 'new') and before and new != before and all(n <= b for n, b in zip(new, before)):
            lowered.append(app)
        else:
            continue
        fresh[app] = '"%s"' % '","'.join([app] + [str(n) for n in new])
    lines = [fresh.pop(next(iter(csv.reader([line])), [''])[0], line) for line in text.splitlines()]
    return '\n'.join(lines + [fresh[app] for app in sorted(fresh)]) + '\n', lowered, added


def show(kind, app, old, new):
    text = lambda row: ','.join(map(str, row)) if row else '-'
    if kind == 'down':
        return 'down %s %s' % (app, ' '.join('%+d' % (n - o) for n, o in zip(new, old)))
    if kind == 'new':
        return 'new %s %s' % (app, text(new))
    if kind == 'FAILED':
        return 'FAILED %s %s' % ('cur' if new is None else 'parent', app)
    return '%s %s %s -> %s' % (kind, app, text(old), text(new))


def selftest():
    row = lambda *n: tuple(map(str, n))
    checked = {'a': row(10, 20, 3, 4), 'b': row(10, 20, 3, 4), 'c': row(10, 20, 3, 4), 'd': row(10, 20, 3, 4),
               'e': row(10, 20, 3, 4), 'f': row(10, 20, 3, 4), 'h': row(10, 20, 3, 4)}
    par = dict(checked, c=row(11, 20, 3, 4))
    cur = {'a': row(9, 20, 3, 4), 'b': row(9, 21, 3, 4), 'c': row(12, 20, 3, 4), 'd': row(10, 20, 3, 4),
           'e': row(11, 20, 3, 4), 'g': row(1, 2, 3, 4), 'h': row(10, '', 3, 4)}
    found = classify(list('abcdefgh'), cur, par, checked, checked, {'e'}, set('abcdefh'))
    want = [('down', 'a'), ('UP', 'b'), ('ENV-UP', 'c'), ('ignored', 'e'), ('FAILED', 'f'), ('new', 'g'), ('FAILED', 'h')]
    bad = [] if [f[:2] for f in found] == want else ['classify: %r' % (found,)]
    text = '"app","p","q","r","s"\n' + ''.join('"%s","%s"\n' % (a, '","'.join(r)) for a, r in sorted(checked.items()))
    out, lowered, added = apply_rows(text, found, perf_rows.load(text))
    if (lowered, added) != (['a'], ['g']):
        bad.append('apply: %r %r' % (lowered, added))
    stale = classify(['a'], {'a': row(10, 20, 3, 4)}, {'a': row(5, 20, 3, 4)}, checked, checked, set(), {'a'})
    own = classify(['a'], {'a': row(9, 20, 3, 4)}, checked, checked, {'a': row(8, 20, 3, 4)}, set(), {'a'})
    if [stale[0][0], own[0][0]] != ['ENV-UP', 'UP']:
        bad.append('hidden rise: %r %r' % (stale, own))
    errors, low, new = perf_rows.compare(text, out)
    if (errors, low, new) != ([], ['a'], ['g']):
        bad.append('perf_rows rejects the written file: %r' % ((errors, low, new),))
    if apply_rows(text, [], perf_rows.load(text))[0] != text:
        bad.append('apply without changes rewrites the file')
    import splitlib
    shares = splitlib.split_by_cost(['big', 'a', 'b', 'c', 'd'], lambda i: 8 if i == 'big' else 1, [4, 4], [1, 4])
    if 'big' not in shares[0] or sum(map(len, shares)) != 5 or len(shares[1]) < 4:
        bad.append('split_by_cost: %r' % (shares,))
    with tempfile.TemporaryDirectory() as repo:
        os.mkdir(repo + '/src')
        for name in ('dcc', 'dccpeep', 'dccmake', 'src/a.c'):
            open(os.path.join(repo, name), 'w').close()
            os.utime(os.path.join(repo, name), (1000, 1000))
        if splitlib.fz.build_problem(repo):
            bad.append('fresh build refused')
        os.utime(repo + '/src/a.c', (2000, 2000))
        if 'a.c is newer' not in (splitlib.fz.build_problem(repo) or ''):
            bad.append('stale build accepted')
        os.remove(repo + '/dccpeep')
        if 'not built' not in (splitlib.fz.build_problem(repo) or ''):
            bad.append('missing binary accepted')
    for line in bad:
        print('SELFTEST FAIL', line)
    print('SELFTEST %s' % ('FAIL' if bad else 'PASS'))
    return bool(bad)


def main():
    if '--selftest' in sys.argv:
        return selftest()
    if '--worker' in sys.argv:
        parser = argparse.ArgumentParser()
        parser.add_argument('--worker', action='store_true')
        parser.add_argument('--list', required=True)
        parser.add_argument('--root', required=True)
        parser.add_argument('--jobs', type=int, required=True)
        parser.add_argument('--timeout', type=int, required=True)
        return worker(parser.parse_args())
    import splitlib
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('cur')
    parser.add_argument('parent')
    parser.add_argument('task')
    parser.add_argument('--apps', help='comma-separated tests (default: all)')
    parser.add_argument('--apply', action='store_true', help='write lowered and new rows to the baseline file of <cur>')
    parser.add_argument('--timeout', type=int, default=30, help='seconds per program run (default 30)')
    parser.add_argument('--limit', type=int, default=1800, help='seconds for the share of one host (default 1800)')
    parser.add_argument('--keep', action='store_true', help='keep the copies of the trees')
    splitlib.add_common_args(parser)
    args = parser.parse_args()
    if args.extra or args.env:
        parser.error('--extra and --env do not apply to the suite')
    splitlib.check_common(parser, args)
    cur, par = os.path.realpath(args.cur), os.path.realpath(args.parent)
    for repo in (cur, par):
        if not os.path.isfile(os.path.join(repo, perf_rows.ROWS)):
            parser.error('%s is not a dcc repo' % repo)
    tests = lambda repo: {n[:-2] for n in os.listdir(os.path.join(repo, 'tests')) if n.endswith('.c')}
    with open(os.path.join(cur, 'tests/_test_overrides.json')) as handle:
        overrides = {o['name']: o for o in json.load(handle)['apps']}
    in_parent = tests(par)
    apps = {a for a in tests(cur) if not overrides.get(a, {}).get('ignore')}
    if args.apps:
        wanted = set(args.apps.split(','))
        if wanted - apps:
            parser.error('unknown or ignored test(s): %s' % ' '.join(sorted(wanted - apps)))
        apps = wanted
    checked = []
    for repo in (cur, par):
        with open(os.path.join(repo, perf_rows.ROWS)) as handle:
            checked.append((handle.read(),))
    cur_text, par_rows = checked[0][0], perf_rows.load(checked[1][0])

    confs, claims = splitlib.select_hosts(parser, args)   # claims: held until exit
    weights = splitlib.fz.weights_for('PERF', confs, splitlib.fz.load_stats())[0]
    cost = lambda app: BUILD_COST + sum(int(n or 0) for n in (par_rows.get(app) or ())[:2])
    shares = splitlib.split_by_cost(apps, cost, weights, [c['jobs'] for c in confs])
    hosts = [splitlib.SplitHost(c, cur, args.task, 'perf', dict(zip(TREES, (cur, par))),
                                [os.path.join(HERE, n) for n in ('perfsplit.py', 'perf_rows.py', 'splitlib.py', 'fuzzsplit.py')],
                                copy_local=True, require_built=False) for c in confs]
    for host, share in zip(hosts, shares):
        host.files = share
    print('PERF: %d tests x 2 trees; ' % len(apps) + ' '.join('%s %d' % (h.name, len(h.files)) for h in hosts), flush=True)
    if args.dry_run:
        return 0

    def command(host):
        host.write_list(host.root + '/perf.list', '\n'.join(host.files) + '\n')
        return 'python3 %s --worker --list %s/perf.list --root %s --jobs %d --timeout %d' % (
            host.script(os.path.join(HERE, 'perfsplit.py')), host.root, host.root, host.jobs, args.timeout)

    good = splitlib.run_workers(hosts, command, args.limit, memory_gb=16)
    rows = {name: {} for name in TREES}
    for host in hosts:
        for line in (host.result or {'text': ''})['text'].splitlines():
            parts = line.split('\t')
            if parts[0] == 'ROW' and len(parts) == 4:
                rows[parts[1]][parts[2]] = tuple(parts[3].split(','))
            elif parts[0] == 'LOG' and 'SUCCESS' not in line:
                print('    [%s %s] %s' % (host.name, parts[1], parts[-1]))
    if not good:
        print('PERF FAIL: host errors; the scratch directories are kept')
        return 1
    if not args.apps:
        splitlib.learn('PERF', hosts, cost)
    if not args.keep:
        for host in hosts:
            host.cleanup()
    ignored = {a for a, o in overrides.items() if o.get('perf_ignore')}
    found = classify(sorted(apps), rows['cur'], rows['par'], par_rows, perf_rows.load(cur_text), ignored, in_parent)
    order = ['FAILED', 'UP', 'ENV-UP', 'ENV', 'ignored', 'new', 'down']
    for entry in sorted(found, key=lambda f: order.index(f[0])):
        print(show(*entry))
    downs = [f for f in found if f[0] == 'down']
    total = [sum(new[i] - old[i] for _, _, old, new in downs) for i in range(4)]
    if args.apply:
        text, lowered, added = apply_rows(cur_text, found, perf_rows.load(cur_text))
        target = os.path.join(cur, perf_rows.ROWS)
        with open(target) as handle:
            if handle.read() != cur_text:
                print('PERF FAIL: %s changed during the run; nothing was applied' % target)
                return 1
        if text != cur_text:
            with open(target + '.new', 'w') as handle:
                handle.write(text)
            shutil.copymode(target, target + '.new')
            os.replace(target + '.new', target)
        print('applied: %d row(s) lowered, %d added' % (len(lowered), len(added)))
    count = lambda kind: sum(f[0] == kind for f in found)
    bad = count('UP') + count('ENV-UP') + count('FAILED')
    print('PERF %s: %d tests, %d up, %d failed, %d down (sum %s), %d new, %d env' % (
        'FAIL' if bad else 'PASS', len(apps), count('UP') + count('ENV-UP'), count('FAILED'), len(downs),
        ' '.join('%+d' % n for n in total), count('new'), count('ENV')))
    return bool(bad)


if __name__ == '__main__':
    sys.exit(main())
