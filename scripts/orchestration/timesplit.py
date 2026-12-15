#!/usr/bin/env python3
"""timesplit.py <cur-repo> <parent-repo> <task> (--extra DIR [--extra DIR2] | --tests) [--rounds N] [--limit R]
               [--modes "plain: g:-g gline:-gline"] [--allow-local] [--hosts a,b] [--keep] [--dry-run] [--selftest]

Compile-time regression check without load noise: is the current compiler slower than the parent's, file by file?
It claims ONE idle host EXCLUSIVELY (the fuzzsplit claim file + /tmp/dcc-heavy.lock, both held until the run ends; a host whose
load per core is above 0.5 is refused, remote hosts only unless --allow-local, else it waits for one like the other splitters),
rsyncs both trees there and builds them (under the lock), and then, for every file and every mode, times the two compilers
interleaved (parent, cur, parent, cur, ...) --rounds times (default 5; at most --budget seconds (default 30) per file and mode
once one round is done, so a minute-long file is timed once or twice), one compile at a time, the wall clock of
`dcc -I. [-I <file dir>] <mode options> <file> -o <scratch>.mac` (timeout 120 s), and keeps the best of each.
Before the first compile the host's CPU busy fraction (/proc/stat over 3 s) must be <= 0.5 (it waits up to --quiet-wait seconds,
default 1800, then refuses); after the last compile the load of OTHER processes during the run (/proc/stat busy cores minus
the one core the harness used, per core) must still be <= 0.5, else the result is `TIME INVALID` (loadavg is only shown)
(exit 2) because the timings are not trustworthy.
Report (per file x mode row; rows whose PARENT best is below --min-ms, default 20 ms, are left out of the ratio statistics
but counted in the totals): the median, the 90th percentile and the maximum ratio cur/parent (with the file), the total-time
ratio (sum cur / sum parent), a line per mode, and every row above 1.5x. `TIME PASS` when max ratio <= --limit (default 3.0)
and the total ratio <= 1.15; otherwise `TIME FAIL` (exit 1). Parent and cur rc differing is listed as `RC` (informational).
Output also as <cur-repo>/build/timesplit/<task>.tsv (file, mode, parent_ms, cur_ms, ratio, rc_parent, rc_cur, runs).
The trees are compiled with the headers of the CUR tree for both compilers (as rgsplit.py does), so only compiler speed differs.
--allow-local times on this machine with the trees in place (they must be built; the machine is then NOT quiet unless
you made it so). The scratch directory ~/dcc-sync-orch-ts-<task> is removed at the end (--keep to keep it).
--selftest runs the unit tests (statistics, parsers) and a worker run with fixture compilers.
Typical: timesplit.py ~/dcc-wt/cur ~/dcc-wt/base S3p6 --tests --rounds 5
"""
import argparse
import os
import re
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
GLOBS = ('tests', 'tests/diagnostics', 'tests/mir-clobber')
DEFAULT_MODES = 'plain: g:-g gline:-gline'
MAX_LOAD = 0.5
TOTAL_LIMIT = 1.15
SLOW_RATIO = 1.5
BUILD = ('export PATH=$HOME/GitHub/ntvcm:$PATH; cd %s && python3 scripts/build-dcc.py --skip-debug-host --jobs %d '
         '>build-ts.log 2>&1 || { tail -n 15 build-ts.log; exit 1; }')


# ---------------------------------------------------------------- pure functions
def parse_mode(spec):
    """`tag:options[@NAME=V,...]` -> (tag, option list, [(name, value)]); ValueError when malformed."""
    head, _, env = spec.partition('@')
    match = re.fullmatch(r'([A-Za-z0-9_]+):([A-Za-z0-9_.=+/,-]*)', head)
    if not match:
        raise ValueError('mode %r: want tag:options (tag letters/digits, options without spaces)' % spec)
    pairs = []
    if '@' in spec:
        for item in env.split(','):
            found = re.fullmatch(r'([A-Za-z_][A-Za-z0-9_]*)=([A-Za-z0-9_.:/=+-]*)', item)
            if not found:
                raise ValueError('mode %r: environment wants NAME=VALUE after @, got %r' % (spec, item))
            pairs.append(found.groups())
    return match.group(1), [match.group(2)] if match.group(2) else [], pairs


def percentile(values, pct):
    """Nearest-rank percentile of a non-empty list."""
    ordered = sorted(values)
    rank = max(1, -(-len(ordered) * pct // 100))
    return ordered[int(rank) - 1]


def median(values):
    ordered = sorted(values)
    mid = len(ordered) // 2
    return ordered[mid] if len(ordered) % 2 else (ordered[mid - 1] + ordered[mid]) / 2


def parse_rows(text):
    """Worker log -> rows {file, mode, parent, cur, rc_p, rc_c, runs} (times in ms), plus the LOAD lines' numbers."""
    rows, loads = [], {}
    for line in text.splitlines():
        fields = line.split('\t')
        if fields[0] == 'T' and len(fields) == 8:
            rows.append({'file': fields[1], 'mode': fields[2], 'parent': float(fields[3]), 'cur': float(fields[4]),
                         'rc_p': fields[5], 'rc_c': fields[6], 'runs': int(fields[7])})
        else:
            match = re.match(r'^LOAD (pre|post) busy=([0-9.]+) loadavg=([0-9.]+)', line)
            if match:
                loads[match.group(1)] = (float(match.group(2)), float(match.group(3)))
    return rows, loads


def summarize(rows, min_ms=20.0):
    """Statistics over the rows. Ratios use only rows with parent >= min_ms; totals use every row."""
    def block(subset):
        used = [(r['cur'] / r['parent'], r) for r in subset if r['parent'] >= min_ms]
        sum_p, sum_c = sum(r['parent'] for r in subset), sum(r['cur'] for r in subset)
        out = {'rows': len(subset), 'used': len(used), 'sum_parent': sum_p, 'sum_cur': sum_c,
               'total': sum_c / sum_p if sum_p else 1.0}
        if used:
            ratios = [x[0] for x in used]
            top = max(used, key=lambda x: (x[0], x[1]['file']))
            out.update(median=median(ratios), p90=percentile(ratios, 90), max=top[0], max_row=top[1])
        return out

    modes = []
    for row in rows:
        if row['mode'] not in modes:
            modes.append(row['mode'])
    overall = block(rows)
    overall['per_mode'] = {m: block([r for r in rows if r['mode'] == m]) for m in modes}
    overall['slow'] = sorted(((r['cur'] / r['parent'], r) for r in rows
                              if r['parent'] >= min_ms and r['cur'] / r['parent'] > SLOW_RATIO),
                             key=lambda x: -x[0])
    overall['rc_diff'] = [r for r in rows if r['rc_p'] != r['rc_c']]
    return overall


def verdict(stats, limit):
    """('PASS'|'FAIL', reasons)."""
    reasons = []
    if 'max' not in stats:
        reasons.append('no row with a parent time above the minimum')
    elif stats['max'] > limit:
        reasons.append('max ratio %.2f > %.2f (%s %s)' % (stats['max'], limit, stats['max_row']['file'],
                                                          stats['max_row']['mode']))
    if stats['total'] > TOTAL_LIMIT:
        reasons.append('total ratio %.3f > %.2f' % (stats['total'], TOTAL_LIMIT))
    return ('FAIL' if reasons else 'PASS'), reasons


def other_load(before, after, ncpu, own_cores=1.0):
    """Busy cores of other processes per core between two /proc/stat `cpu` samples (lists of jiffies)."""
    total = sum(after) - sum(before)
    if total <= 0:
        return 0.0
    idle = (after[3] + (after[4] if len(after) > 4 else 0)) - (before[3] + (before[4] if len(before) > 4 else 0))
    return max(0.0, (total - idle) / total * ncpu - own_cores) / ncpu


# ---------------------------------------------------------------- worker (runs on the host, stdlib only)
def cpu_times():
    with open('/proc/stat') as handle:
        return [int(x) for x in handle.readline().split()[1:]]


def loadavg():
    with open('/proc/loadavg') as handle:
        return float(handle.read().split()[0])


def run_timed(argv, env, cwd, timeout):
    start = time.perf_counter()
    try:
        rc = subprocess.run(['timeout', '-k', '5', str(timeout)] + argv, cwd=cwd, env=env, stdin=subprocess.DEVNULL,
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode
    except OSError:
        rc = 127
    return (time.perf_counter() - start) * 1000.0, rc


def worker(args):
    ncpu = os.cpu_count() or 1
    waited = time.time()
    while True:
        before = cpu_times()
        time.sleep(3)
        busy = other_load(before, cpu_times(), ncpu, 0.0)
        print('LOAD pre busy=%.3f loadavg=%.2f' % (busy, loadavg()), flush=True)
        if busy <= args.max_load:
            break
        if time.time() - waited > args.quiet_wait:
            print('REFUSED: host busy fraction %.2f > %.2f for %ds' % (busy, args.max_load, args.quiet_wait), flush=True)
            return 3
        time.sleep(20)
    os.makedirs(args.work, exist_ok=True)
    with open(args.list) as handle:
        files = [x.strip() for x in handle if x.strip()]
    modes = [parse_mode(m) for m in args.modes.split()]
    out = os.path.join(args.work, 'x.mac')
    compilers = (('parent', os.path.join(args.parent, 'dcc')), ('cur', os.path.join(args.cur, 'dcc')))
    start_cpu, start = cpu_times(), time.time()
    for name in files:
        inc = ['-I', os.path.dirname(name)] if os.path.isabs(name) else []
        for tag, opts, pairs in modes:
            env = dict(os.environ, **dict(pairs))
            best = {'parent': None, 'cur': None}
            rcs, spent, runs = {}, time.time(), 0
            for _ in range(args.rounds):
                for who, dcc in compilers:
                    ms, rcs[who] = run_timed([dcc, '-I.'] + inc + opts + [name, '-o', out], env, args.cur, args.timeout)
                    best[who] = ms if best[who] is None else min(best[who], ms)
                runs += 1
                if time.time() - spent > args.budget:
                    break
            print('T\t%s\t%s\t%.3f\t%.3f\t%s\t%s\t%d' % (name, tag, best['parent'], best['cur'], rcs['parent'],
                                                       rcs['cur'], runs), flush=True)
    noisy = other_load(start_cpu, cpu_times(), ncpu, 1.0)
    print('LOAD post busy=%.3f loadavg=%.2f' % (noisy, max(0.0, loadavg() - 1.0)), flush=True)
    print('done', flush=True)
    return 0


# ---------------------------------------------------------------- selftest
def selftest():
    failures = []

    def check(name, got, want):
        if got != want:
            failures.append('%s: got %r want %r' % (name, got, want))
            print('FAIL %s: got %r want %r' % (name, got, want))

    check('percentile', percentile(list(range(1, 11)), 90), 9)
    check('percentile one', percentile([5.0], 90), 5.0)
    check('median even', median([1, 2, 3, 4]), 2.5)
    check('mode', parse_mode('g:-g'), ('g', ['-g'], []))
    check('mode empty', parse_mode('plain:'), ('plain', [], []))
    check('mode env', parse_mode('a:-c@X=1,Y=2')[2], [('X', '1'), ('Y', '2')])
    try:
        parse_mode('bad mode')
        check('mode bad', 'no error', 'error')
    except ValueError:
        pass
    text = ('LOAD pre busy=0.010 loadavg=0.50\nT\ta.c\tplain\t100.000\t110.000\t0\t0\t5\n'
            'T\tb.c\tplain\t10.000\t30.000\t0\t1\t5\nT\tc.c\tg\t200.000\t500.000\t0\t0\t2\n'
            'LOAD post busy=0.020 loadavg=0.10\ndone\n')
    rows, loads = parse_rows(text)
    check('rows', len(rows), 3)
    check('loads', loads, {'pre': (0.01, 0.5), 'post': (0.02, 0.1)})
    st = summarize(rows)
    check('used', st['used'], 2)
    check('max', round(st['max'], 3), 2.5)
    check('max file', st['max_row']['file'], 'c.c')
    check('median', round(st['median'], 3), 1.8)
    check('total', round(st['total'], 3), round(640 / 310, 3))
    check('slow', [r['file'] for _, r in st['slow']], ['c.c'])
    check('rc diff', [r['file'] for r in st['rc_diff']], ['b.c'])
    check('per mode', sorted(st['per_mode']), ['g', 'plain'])
    check('verdict fail', verdict(st, 3.0)[0], 'FAIL')
    same = summarize([{'file': 'a.c', 'mode': 'm', 'parent': 50.0, 'cur': 51.0, 'rc_p': '0', 'rc_c': '0', 'runs': 5}])
    check('verdict pass', verdict(same, 3.0)[0], 'PASS')
    check('verdict max', verdict(summarize(rows[:1] + rows[2:]), 2.0)[0], 'FAIL')
    check('verdict empty', verdict(summarize([dict(rows[1])]), 3.0)[0], 'FAIL')
    check('other load', round(other_load([0, 0, 0, 100], [100, 0, 100, 200], 4, 1.0), 3), round((2 / 3 * 4 - 1) / 4, 3))
    check('other load idle', other_load([0, 0, 0, 100], [0, 0, 0, 200], 4, 0.0), 0.0)

    scratch = os.path.join(os.environ.get('DCC_ORCH_HOME') or os.path.expanduser('~/dcc-plan'), 'probe', 'selftest', 'ts-selftest')
    os.makedirs(os.path.join(scratch, 'cur'), exist_ok=True)
    os.makedirs(os.path.join(scratch, 'par'), exist_ok=True)
    for tree, delay in (('par', '0.05'), ('cur', '0.10')):
        path = os.path.join(scratch, tree, 'dcc')
        with open(path, 'w') as handle:
            handle.write('#!/bin/sh\nsleep %s\nexit 0\n' % delay)
        os.chmod(path, 0o755)
    listing = os.path.join(scratch, 'files.list')
    with open(listing, 'w') as handle:
        handle.write('t1.c\n/abs/dir/t2.c\n')
    ns = argparse.Namespace(list=listing, parent=os.path.join(scratch, 'par'), cur=os.path.join(scratch, 'cur'),
                            modes='plain: g:-g', rounds=2, budget=30, timeout=20, max_load=1.0, quiet_wait=60,
                            work=os.path.join(scratch, 'work'))
    import io
    import contextlib
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf):
        rc = worker(ns)
    wrows, wloads = parse_rows(buf.getvalue())
    check('worker rc', rc, 0)
    check('worker rows', len(wrows), 4)
    check('worker ratio', all(1.5 < r['cur'] / r['parent'] < 2.5 for r in wrows), True)
    check('worker post', 'post' in wloads, True)
    for top, dirs, names in os.walk(scratch, topdown=False):
        for n in names:
            os.remove(os.path.join(top, n))
        for d in dirs:
            os.rmdir(os.path.join(top, d))
    os.rmdir(scratch)
    print('selftest: %s' % ('FAIL (%d)' % len(failures) if failures else 'ok'))
    return 1 if failures else 0


# ---------------------------------------------------------------- host side
def corpus(repo, extras, tests):
    files = []
    for directory in GLOBS if tests else ():
        path = os.path.join(repo, directory)
        files += [directory + '/' + n for n in sorted(os.listdir(path)) if n.endswith('.c')]
    for extra in extras:
        for top, dirs, names in os.walk(extra):
            dirs.sort()
            files += [os.path.join(top, n) for n in sorted(names) if n.endswith('.c')]
    return files


def load_per_core(conf):
    """(1-min loadavg / cores, text) of the host."""
    import splitlib
    proc = splitlib.ssh_check(conf, 'cat /proc/loadavg; nproc')
    fields = proc.stdout.split()
    return float(fields[0]) / int(fields[-1]), '%s on %s cores' % (fields[0], fields[-1])


def claim_one(candidates, wait_max, fz):
    """Claim ONE idle, quiet host (claim file + free heavy lock + load per core <= MAX_LOAD); wait for one.
    Returns (conf, claim handle). Nothing else stays claimed."""
    start, told = time.time(), 0
    while True:
        for conf in candidates:
            state, handle = fz.probe_host(conf)
            if state != 'free':
                continue
            try:
                load, text = load_per_core(conf)
            except (OSError, ValueError, IndexError, subprocess.TimeoutExpired):
                handle.close()
                continue
            if load > MAX_LOAD:
                print('timesplit: %s is free but loaded (%s): skipped' % (conf['name'], text), flush=True)
                handle.close()
                continue
            print('timesplit: claimed %s exclusively (load %s)' % (conf['name'], text), flush=True)
            return conf, handle
        if time.time() - start > wait_max:
            raise SystemExit('timesplit: no idle host within %d s' % wait_max)
        if time.time() - told > 60:
            print('timesplit: no idle quiet host among %s; waiting' % ', '.join(c['name'] for c in candidates), flush=True)
            told = time.time()
        time.sleep(5)


def fmt_ratio(stats_block):
    if 'max' not in stats_block:
        return 'no ratio rows; total %.3f' % stats_block['total']
    return 'median %.3f p90 %.3f max %.3f (%s) total %.3f over %d/%d rows' % (
        stats_block['median'], stats_block['p90'], stats_block['max'],
        os.path.basename(stats_block['max_row']['file']), stats_block['total'], stats_block['used'], stats_block['rows'])


def main():
    if '--selftest' in sys.argv:
        return selftest()
    if '--worker' in sys.argv:
        parser = argparse.ArgumentParser()
        parser.add_argument('--worker', action='store_true')
        for name in ('list', 'parent', 'cur', 'modes', 'work'):
            parser.add_argument('--' + name, required=True)
        parser.add_argument('--rounds', type=int, default=5)
        parser.add_argument('--budget', type=float, default=30)
        parser.add_argument('--timeout', type=int, default=120)
        parser.add_argument('--max-load', dest='max_load', type=float, default=MAX_LOAD)
        parser.add_argument('--quiet-wait', dest='quiet_wait', type=int, default=1800)
        return worker(parser.parse_args())
    import splitlib
    fz = splitlib.fz
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('cur')
    parser.add_argument('parent')
    parser.add_argument('task')
    parser.add_argument('--extra', action='append', default=[], metavar='DIR', help='corpus directory (repeatable)')
    parser.add_argument('--tests', action='store_true', help='tests/, tests/diagnostics and tests/mir-clobber of CUR')
    parser.add_argument('--rounds', type=int, default=5)
    parser.add_argument('--limit', type=float, default=3.0, help='max per-file ratio (default 3.0)')
    parser.add_argument('--min-ms', type=float, default=20.0, help='ignore rows whose parent best is below this (default 20)')
    parser.add_argument('--budget', type=float, default=30, help='seconds per file and mode before stopping the rounds')
    parser.add_argument('--timeout', type=int, default=120, help='seconds per compile')
    parser.add_argument('--modes', default=DEFAULT_MODES)
    parser.add_argument('--allow-local', action='store_true', help='also consider (only) this machine')
    parser.add_argument('--hosts', help='comma-separated subset of hosts.conf names')
    parser.add_argument('--wait-max', type=int, default=14400, help='seconds to wait for an idle host')
    parser.add_argument('--quiet-wait', type=int, default=1800)
    parser.add_argument('--keep', action='store_true')
    parser.add_argument('--dry-run', action='store_true')
    args = parser.parse_args()
    if not re.fullmatch(r'[A-Za-z0-9_-]+', args.task):
        parser.error('task must be letters, digits, dash or underscore')
    cur, parent = os.path.realpath(args.cur), os.path.realpath(args.parent)
    for tree in (cur, parent):
        if not os.path.isdir(os.path.join(tree, 'tests')):
            parser.error('%s is not a dcc repo' % tree)
    extras = [os.path.realpath(d) for d in args.extra]
    for directory in extras:
        if not os.path.isdir(directory):
            parser.error('--extra %s is not a directory' % directory)
    if not extras and not args.tests:
        parser.error('give --extra DIR and/or --tests')
    modes = args.modes.split()
    try:
        tags = [parse_mode(m)[0] for m in modes]
    except ValueError as exc:
        parser.error(str(exc))
    if not modes or len(set(tags)) != len(tags):
        parser.error('--modes wants distinct tag:option words')
    files = corpus(cur, extras, args.tests)
    if not files:
        parser.error('no .c files found')
    confs = fz.load_hosts(fz.CONF)
    if args.hosts:
        confs = [c for c in confs if c['name'] in args.hosts.split(',')]
    candidates = sorted([c for c in confs if c['target'] != 'local' or args.allow_local],
                        key=lambda c: (c['target'] == 'local', -c['speed']))
    if not candidates:
        parser.error('no candidate host (remote hosts only unless --allow-local)')
    print('TIME %d files x %d modes x %d rounds x 2 compilers; candidates %s' % (
        len(files), len(modes), args.rounds, ', '.join(c['name'] for c in candidates)), flush=True)
    if args.dry_run:
        return 0
    conf, claim = claim_one(candidates, args.wait_max, fz)
    host = splitlib.SplitHost(conf, cur, args.task, 'ts', {'parent': parent, 'cur': cur},
                              [os.path.join(HERE, 'timesplit.py')], extras, build_cmd='true',
                              require_built=conf['target'] == 'local')
    start = time.time()
    try:
        host.prepare()
        listing = host.root + '/ts.list'
        host.write_list(listing, ''.join((host.hostpath(f) if os.path.isabs(f) else f) + '\n' for f in files))
        build = ''
        if host.copied:
            build = ' && '.join(BUILD % (host.tree(n), host.jobs) for n in ('parent', 'cur')) + ' && '
        driver = (build + 'python3 %s --worker --list %s --parent %s --cur %s --modes %s --rounds %d --budget %s '
                  '--timeout %d --quiet-wait %d --work %s' % (
                      host.script(os.path.join(HERE, 'timesplit.py')), listing, host.tree('parent'), host.tree('cur'),
                      splitlib.shell_quote(' '.join(modes)), args.rounds, args.budget, args.timeout, args.quiet_wait,
                      host.root + '/work'))
        rc, secs, text = host.run_driver(driver, poll=10)
    except Exception as exc:
        print('TIME ERROR on %s: %s' % (conf['name'], exc))
        return 2
    rows, loads = parse_rows(text)
    if rc or 'done' not in text.splitlines():
        print('TIME ERROR: worker on %s failed rc=%d (log %s/build/timesplit/%s-%s.log)' % (conf['name'], rc, cur, args.task,
                                                                                         conf['name']))
        for line in text.splitlines()[-8:]:
            print('    [%s] %s' % (conf['name'], line[:200]))
        return 2
    stats = summarize(rows, args.min_ms)
    outdir = os.path.join(cur, 'build', 'timesplit')
    os.makedirs(outdir, exist_ok=True)
    with open(os.path.join(outdir, args.task + '.tsv'), 'w') as handle:
        handle.write('file\tmode\tparent_ms\tcur_ms\tratio\trc_parent\trc_cur\truns\n')
        for r in rows:
            handle.write('%s\t%s\t%.3f\t%.3f\t%.3f\t%s\t%s\t%d\n' % (r['file'], r['mode'], r['parent'], r['cur'],
                                                                   r['cur'] / r['parent'] if r['parent'] else 0.0,
                                                                   r['rc_p'], r['rc_c'], r['runs']))
    pre, post = loads.get('pre', (0, 0)), loads.get('post', (0, 0))
    print('TIME host=%s rows=%d rounds<=%d ratio rows %d (parent >= %g ms), run %ds; load busy pre %.2f, others during %.2f '
          '(loadavg-1 after %.2f)' % (conf['name'], len(rows), args.rounds, stats['used'], args.min_ms, secs, pre[0],
                                      post[0], post[1]))
    print('TIME all: ' + fmt_ratio(stats))
    for mode, block in stats['per_mode'].items():
        print('TIME mode %s: %s' % (mode, fmt_ratio(block)))
    for ratio, r in stats['slow'][:40]:
        print('TIME SLOW %.2fx %s %s parent %.1f ms cur %.1f ms' % (ratio, r['file'], r['mode'], r['parent'], r['cur']))
    if len(stats['slow']) > 40:
        print('TIME SLOW ... %d more (see the tsv)' % (len(stats['slow']) - 40))
    for r in stats['rc_diff'][:20]:
        print('RC %s %s parent rc %s cur rc %s' % (r['file'], r['mode'], r['rc_p'], r['rc_c']))
    result, reasons = verdict(stats, args.limit)
    clean = post[0] <= MAX_LOAD
    if not rows or not clean:
        print('TIME INVALID: other load during the run %.2f per core > %.1f (timings not trustworthy; tsv %s)' % (
            post[0], MAX_LOAD, os.path.join(outdir, args.task + '.tsv')))
        code = 2
    elif result == 'PASS':
        print('TIME PASS: max %.2f <= %.1f and total %.3f <= %.2f (%d rows, %ds)' % (
            stats['max'], args.limit, stats['total'], TOTAL_LIMIT, len(rows), time.time() - start))
        code = 0
    else:
        print('TIME FAIL: %s (%ds)' % ('; '.join(reasons), time.time() - start))
        code = 1
    if not args.keep:
        host.cleanup()
    claim.close()
    return code


if __name__ == '__main__':
    sys.exit(main())
