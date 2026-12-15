#!/usr/bin/env python3
"""oraclesplit.py <cur-repo> <parent-repo> <task> --extra DIR [--extra DIR2] [--tests] [--modes default,nonarrow[,nopeep]]
                 [--env N=V] [--timeout S] [--keep-same-wrong DIR] [--hosts a,b] [--dry-run] [--no-probe] [--selftest]

The clang-oracle regression check: does the CURRENT compiler produce correct programs wherever the PARENT did?
Every .c below the --extra directories (and with --tests the repo's tests/*.c; each file needs a printing `main`, and
dcc's `int` is 16 bits, so write generator-style programs with fixed-width types) is compiled by the host clang with the
exact flags of chk.sh (-std=gnu99, strict -Werror set, -fsigned-char, ASan+UBSan, no recover) and run once: that output is
the ORACLE. Files clang rejects or whose host run fails or times out are class NOORACLE (listed, not a failure). Then,
for BOTH trees, each file is built with `./dccmake dcc-input=<copy> dcc-output=T ... ntvcm-tool=ntvcm` and run with
`ntvcm -s:0 T.COM` in every mode: default (peep), nonarrow (peep + dcc-no-narrow=true = -fno-narrow), nopeep
(dcc-peep=false). Result per (file, tree, mode): OK, WRONG (output differs from the oracle; the first differing line is
kept), CE (dccmake/dcc failed; first error line kept) or TO (the run timed out, --timeout seconds, default 20).
The pair (parent, cur) of a (file, mode) is then
  OK          both OK
  FIX         parent not OK, cur OK
  SAME-WRONG  both not OK with the same class and the same actual output (or error text): a PRE-EXISTING parent bug,
              NON-BLOCKING (collected into --keep-same-wrong DIR as <task>x<nn>-<name>.c, one per file)
  DIFF-WRONG  both not OK, different output: BLOCKING
  REGRESSION  parent OK, cur not OK: BLOCKING
and MODEDIV is flagged when the default and another mode disagree on the CUR tree (BLOCKING, unless the parent shows the
identical disagreement: then it prints as MODEDIV-OLD and does not block).
Output: one line `<CLASS> <file> <mode> parent=<c> cur=<c> <detail>` per non-OK (file, mode) pair, a per-class table, a
per-host share line, and `ORACLE PASS` (no REGRESSION, DIFF-WRONG or MODEDIV) or `ORACLE FAIL: ...`. The summary
<cur-repo>/build/oraclesplit/<task>.tsv has one row per (file, mode): file, mode, parent_class, parent_sig, cur_class,
cur_sig, pair_class, detail (tab separated). Exit 0 only on ORACLE PASS (1 on FAIL or host error, 2 usage).
Hosts: the fuzzsplit machinery (splitlib.py): idle hosts of hosts.conf are probed and claimed, `local` is included, the
file list is split by jobs x speed, trees and corpus are rsynced to ~/dcc-sync-orch-oracle-<task>/ and built there, the
share runs under /tmp/dcc-heavy.lock, the scratch dir is removed when every host finished rc=0. A host without clang or
ntvcm (~/GitHub/ntvcm/ntvcm or PATH) is reported and excluded. Per-file work lives in a private scratch dir deleted per
file. --env NAME=VALUE (repeatable) reaches dccmake/dcc on every host. Programs may be named anything (they are copied
to a CP/M-safe name); `#include "x.h"` finds headers next to the source (-I <dir> for clang and dcc).
--selftest runs the unit tests of the pure functions (classification, record parsing, mode divergence).
Typical: oraclesplit.py ~/dcc-wt/cur ~/dcc-wt/integration S3p6 --extra ~/dcc-plan/probe/S3p6/cr --keep-same-wrong ~/dcc-plan/gaps
"""
import argparse
import concurrent.futures
import hashlib
import os
import re
import shutil
import signal
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
CLASSES = ('OK', 'FIX', 'SAME-WRONG', 'DIFF-WRONG', 'REGRESSION')
BLOCKING = ('REGRESSION', 'DIFF-WRONG', 'MODEDIV')
ALL_MODES = ('default', 'nonarrow', 'nopeep')
CLANG = ('clang -std=gnu99 -Wno-everything -Werror=return-type -Werror=implicit-function-declaration '
         '-Werror=uninitialized -Werror=sometimes-uninitialized -Werror=format -Werror=int-conversion '
         '-Werror=incompatible-pointer-types -Werror=implicit-int -fsigned-char -fno-common -ffp-contract=off '
         '-fsanitize=address,undefined -fno-sanitize-recover=all -fno-pie -no-pie').split()
WINDOW = 'ORACLE'   # speed window; no stats are written by this tool, the weights come from the other windows


def classify_pair(parent, cur):
    """parent, cur: (class, signature) with class in OK/WRONG/CE/TO -> OK/FIX/SAME-WRONG/DIFF-WRONG/REGRESSION."""
    if parent[0] == 'OK':
        return 'OK' if cur[0] == 'OK' else 'REGRESSION'
    if cur[0] == 'OK':
        return 'FIX'
    return 'SAME-WRONG' if tuple(parent) == tuple(cur) else 'DIFF-WRONG'


def mode_divergence(records, file, modes):
    """[(mode, parent_diverges_identically)] for the modes whose cur result differs from the cur default result.
    records: (file, tree, mode) -> (class, signature, detail)."""
    out = []
    base = records.get((file, 'cur', 'default'))
    if not base:
        return out
    for mode in modes:
        if mode == 'default' or (file, 'cur', mode) not in records:
            continue
        cur = records[(file, 'cur', mode)][:2]
        if cur != base[:2]:
            same_old = ((file, 'parent', 'default') in records and (file, 'parent', mode) in records
                        and records[(file, 'parent', mode)][:2] == cur
                        and records[(file, 'parent', 'default')][:2] == base[:2])
            out.append((mode, same_old))
    return out


def first_difference(expected, actual):
    want, got = expected.split(b'\n'), actual.split(b'\n')
    for index in range(max(len(want), len(got))):
        w = want[index] if index < len(want) else None
        g = got[index] if index < len(got) else None
        if w != g:
            show = lambda b: 'EOF' if b is None else repr(b.decode('latin-1'))[:100]
            return 'line %d: want %s got %s' % (index + 1, show(w), show(g))
    return 'no difference'


def error_line(text):
    """The first diagnostic line of a failed dccmake/dcc log with directories stripped (so two trees compare equal)."""
    for line in text.splitlines():
        if re.search(r'error|fatal|undefined|cannot|unresolved', line, re.I):
            return re.sub(r'[^\s:()]*/', '', line.strip())[:200]
    lines = [l for l in text.splitlines() if l.strip()]
    return re.sub(r'[^\s:()]*/', '', lines[-1].strip())[:200] if lines else 'build failed'


def sig(data):
    return hashlib.md5(data if isinstance(data, bytes) else data.encode('latin-1', 'replace')).hexdigest()[:10]


def tidy(text):
    return re.sub(r'[\t\r\n]+', ' ', text)


# ---------------------------------------------------------------- worker (runs on every host)
def run_cmd(argv, cwd=None, timeout=60, env=None):
    """(rc, stdout bytes, stderr bytes); rc None on timeout (the whole process group is killed)."""
    proc = subprocess.Popen(argv, cwd=cwd, env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                            start_new_session=True)
    try:
        out, err = proc.communicate(timeout=timeout)
        return proc.returncode, out, err
    except subprocess.TimeoutExpired:
        try:
            os.killpg(proc.pid, signal.SIGKILL)
        except OSError:
            pass
        out, err = proc.communicate()
        return None, out, err


def build_and_run(tree, src, incdir, scratch, tag, mode, timeout, env):
    """('RAN', cleaned stdout bytes, '') or (CE|TO, signature, detail)."""
    build = os.path.join(scratch, 'b-' + tag)
    argv = ['./dccmake', 'dcc-input=' + src, 'dcc-output=T', 'dcc-build-dir=' + build,
            'dcc-peep=' + ('false' if mode == 'nopeep' else 'true'), 'dcc-stack-check=false',
            'dcc-stack-bytes=' + os.environ.get('STK', '4096'), 'dcc-floatio=true', 'dcc-flongio=true',
            'ntvcm-tool=ntvcm', 'dcc-include-directory=' + incdir]
    if mode == 'nonarrow':
        argv.append('dcc-no-narrow=true')
    rc, out, err = run_cmd(argv, cwd=tree, timeout=max(timeout * 6, 120), env=env)
    com = os.path.join(build, 'T.COM')
    if rc is None:
        return 'TO', '-', 'build timed out'
    if rc != 0 or not os.path.exists(com):
        line = error_line((out + err).decode('latin-1'))
        return 'CE', sig(line), line
    rc, out, err = run_cmd(['ntvcm', '-s:0', 'T.COM'], cwd=build, timeout=timeout, env=env)
    if rc is None:
        return 'TO', '-', 'run timed out after %ds' % timeout
    return 'RAN', out.replace(b'\r', b''), ''


def oracle_file(path, trees, modes, timeout, work, env):
    """The result lines (tab separated, no newline) of one file."""
    start = time.time()
    scratch = os.path.join(work, 'w-%s' % sig(path))
    shutil.rmtree(scratch, ignore_errors=True)
    os.makedirs(scratch)
    lines = []
    try:
        incdir = os.path.dirname(path)
        src = os.path.join(scratch, 'P.c')
        shutil.copyfile(path, src)
        rc, out, err = run_cmd(CLANG + ['-I', incdir, src, '-o', os.path.join(scratch, 'host')], timeout=120)
        if rc != 0:
            lines.append('NOORACLE\t%s\tclang rejects: %s' % (path, tidy(error_line(err.decode('latin-1')))))
            return lines
        rc, expected, err = run_cmd([os.path.join(scratch, 'host')], cwd=scratch, timeout=timeout)
        if rc is None or rc != 0:
            lines.append('NOORACLE\t%s\thost run %s' % (path, 'timed out' if rc is None else 'failed rc=%d' % rc))
            return lines
        for name, tree in trees:
            for mode in modes:
                state, actual, detail = build_and_run(tree, src, incdir, scratch, name + mode, mode, timeout, env)
                if state == 'RAN':
                    state, detail = ('OK', '') if actual == expected else ('WRONG', first_difference(expected, actual))
                    actual = sig(actual) if state == 'WRONG' else '-'
                lines.append('RES\t%s\t%s\t%s\t%s\t%s\t%s' % (path, name, mode, state, actual, tidy(detail)))
                shutil.rmtree(os.path.join(scratch, 'b-' + name + mode), ignore_errors=True)
    finally:
        shutil.rmtree(scratch, ignore_errors=True)
        lines.append('TIME\t%d\t%s' % ((time.time() - start) * 1000, path))
    return lines


def worker(args):
    with open(args.list) as handle:
        files = [l.rstrip('\n') for l in handle if l.strip()]
    os.makedirs(args.work, exist_ok=True)
    env = dict(os.environ)
    ntvcm = os.path.expanduser('~/GitHub/ntvcm')
    if ntvcm not in env.get('PATH', '').split(':'):
        env['PATH'] = ntvcm + ':' + env.get('PATH', '')
    trees = [('cur', args.cur), ('parent', args.parent)]
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        for lines in pool.map(lambda f: oracle_file(f, trees, args.modes.split(','), args.timeout, args.work, env),
                              files):
            print('\n'.join(lines), flush=True)
    print('done')
    shutil.rmtree(args.work, ignore_errors=True)
    return 0


# ---------------------------------------------------------------- controller
def parse_records(text):
    """Worker log text -> (records {(file, tree, mode): (class, sig, detail)}, noracle {file: reason}, times)."""
    records, noracle, times = {}, {}, {}
    for line in text.splitlines():
        parts = line.split('\t')
        if parts[0] == 'RES' and len(parts) == 7:
            records[(parts[1], parts[2], parts[3])] = (parts[4], parts[5], parts[6])
        elif parts[0] == 'NOORACLE' and len(parts) == 3:
            noracle[parts[1]] = parts[2]
        elif parts[0] == 'TIME' and len(parts) == 3:
            times[parts[2]] = int(parts[1])
    return records, noracle, times


def analyze(records, modes):
    """-> rows [(file, mode, parent, cur, pair_class, detail)] and moddiv [(file, mode, old)]."""
    rows, moddiv = [], []
    for f in sorted({f for f, _, _ in records}):
        for mode in modes:
            p, c = records.get((f, 'parent', mode)), records.get((f, 'cur', mode))
            if p and c:
                rows.append((f, mode, p, c, classify_pair(p[:2], c[:2]), c[2] or p[2]))
        for mode, old in mode_divergence(records, f, modes):
            moddiv.append((f, mode, old))
    return rows, moddiv


def report(rows, moddiv, noracle, modes):
    """-> (one line per non-OK pair, table lines, number of blocking results)."""
    lines = []
    for f, mode, p, c, cls, detail in rows:
        if cls != 'OK':
            lines.append('%s %s %s parent=%s cur=%s %s' % (cls, f, mode, p[0], c[0], detail))
    for f, mode, old in moddiv:
        lines.append('%s %s %s default vs %s differ on the cur tree' % ('MODEDIV-OLD' if old else 'MODEDIV', f, mode, mode))
    for f, why in sorted(noracle.items()):
        lines.append('NOORACLE %s %s' % (f, why))
    counts = {}
    for _, mode, _, _, cls, _ in rows:
        counts.setdefault(cls, {}).setdefault(mode, 0)
        counts[cls][mode] += 1
    counts['MODEDIV'] = {}
    for _, mode, old in moddiv:
        if not old:
            counts['MODEDIV'][mode] = counts['MODEDIV'].get(mode, 0) + 1
    table = ['%-12s' % 'class' + ''.join('%10s' % m for m in modes) + '%8s' % 'total']
    for cls in CLASSES + ('MODEDIV',):
        per = counts.get(cls, {})
        table.append('%-12s' % cls + ''.join('%10d' % per.get(m, 0) for m in modes) + '%8d' % sum(per.values()))
    table.append('%-12s' % 'NOORACLE' + ' ' * (10 * len(modes)) + '%8d' % len(noracle))
    return lines, table, sum(sum(counts.get(c, {}).values()) for c in BLOCKING)


def write_tsv(path, rows):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'w') as handle:
        handle.write('file\tmode\tparent_class\tparent_sig\tcur_class\tcur_sig\tpair_class\tdetail\n')
        for f, mode, p, c, cls, detail in rows:
            handle.write('\t'.join((f, mode, p[0], p[1], c[0], c[1], cls, tidy(detail))) + '\n')


def keep_same_wrong(rows, directory, task):
    os.makedirs(directory, exist_ok=True)
    seen, kept = set(), []
    for f, _, _, _, cls, _ in rows:
        if cls == 'SAME-WRONG' and f not in seen and os.path.isfile(f):
            seen.add(f)
            name = '%sx%02d-%s' % (task, len(seen), re.sub(r'[^A-Za-z0-9_.-]', '_', os.path.basename(f)))
            shutil.copyfile(f, os.path.join(directory, name))
            kept.append(name)
    return kept


def selftest():
    bad = []

    def check(name, got, want):
        if got != want:
            bad.append('%s: got %r want %r' % (name, got, want))

    ok, w1, w2, ce, to = ('OK', '-'), ('WRONG', 'aaa'), ('WRONG', 'bbb'), ('CE', 'e1'), ('TO', '-')
    for name, p, c, want in (('ok', ok, ok, 'OK'), ('fix wrong', w1, ok, 'FIX'), ('fix ce', ce, ok, 'FIX'),
                             ('regr wrong', ok, w1, 'REGRESSION'), ('regr ce', ok, ce, 'REGRESSION'),
                             ('regr to', ok, to, 'REGRESSION'), ('same wrong', w1, w1, 'SAME-WRONG'),
                             ('same ce', ce, ce, 'SAME-WRONG'), ('same to', to, to, 'SAME-WRONG'),
                             ('diff wrong', w1, w2, 'DIFF-WRONG'), ('diff class', w1, ce, 'DIFF-WRONG'),
                             ('diff ce', ce, ('CE', 'e2'), 'DIFF-WRONG')):
        check(name, classify_pair(p, c), want)
    check('first diff', first_difference(b'a\nb\nc', b'a\nX\nc'), "line 2: want 'b' got 'X'")
    check('first diff short', first_difference(b'a\nb', b'a'), "line 2: want 'b' got EOF")
    check('error line', error_line('x\n/tmp/q/d1/a.c:3: error: bad thing\n'), 'a.c:3: error: bad thing')
    text = '\n'.join(('RES\tf.c\tparent\tdefault\tOK\t-\t', 'RES\tf.c\tcur\tdefault\tOK\t-\t',
                      'RES\tf.c\tparent\tnonarrow\tWRONG\taaa\tline 1: want 1 got 2',
                      'RES\tf.c\tcur\tnonarrow\tWRONG\taaa\tline 1: want 1 got 2',
                      'RES\tg.c\tparent\tdefault\tOK\t-\t', 'RES\tg.c\tcur\tdefault\tWRONG\tzzz\tline 2: x',
                      'RES\tg.c\tparent\tnonarrow\tOK\t-\t', 'RES\tg.c\tcur\tnonarrow\tOK\t-\t',
                      'RES\th.c\tparent\tdefault\tWRONG\tq\td', 'RES\th.c\tcur\tdefault\tWRONG\tq\td',
                      'RES\th.c\tparent\tnonarrow\tOK\t-\t', 'RES\th.c\tcur\tnonarrow\tOK\t-\t',
                      'NOORACLE\tn.c\tclang rejects: x', 'TIME\t12\tf.c'))
    records, noracle, times = parse_records(text)
    rows, moddiv = analyze(records, ['default', 'nonarrow'])
    check('rows', [(r[0], r[1], r[4]) for r in rows],
          [('f.c', 'default', 'OK'), ('f.c', 'nonarrow', 'SAME-WRONG'), ('g.c', 'default', 'REGRESSION'),
           ('g.c', 'nonarrow', 'OK'), ('h.c', 'default', 'SAME-WRONG'), ('h.c', 'nonarrow', 'OK')])
    check('moddiv', moddiv, [('f.c', 'nonarrow', True), ('g.c', 'nonarrow', False), ('h.c', 'nonarrow', True)])
    check('noracle', noracle, {'n.c': 'clang rejects: x'})
    lines, table, blocking = report(rows, moddiv, noracle, ['default', 'nonarrow'])
    check('blocking', blocking, 2)   # one REGRESSION + one new MODEDIV
    check('lines', [l.split()[0] for l in lines],
          ['SAME-WRONG', 'REGRESSION', 'SAME-WRONG', 'MODEDIV-OLD', 'MODEDIV', 'MODEDIV-OLD', 'NOORACLE'])
    check('table', table[3].split(), ['SAME-WRONG', '1', '1', '2'])
    for line in bad:
        print('SELFTEST FAIL', line)
    print('SELFTEST %s (%d failures)' % ('FAIL' if bad else 'PASS', len(bad)))
    return 1 if bad else 0


def main():
    if '--selftest' in sys.argv:
        return selftest()
    if '--worker' in sys.argv:
        parser = argparse.ArgumentParser()
        parser.add_argument('--worker', action='store_true')
        for name in ('list', 'cur', 'parent', 'modes', 'work'):
            parser.add_argument('--' + name, required=True)
        parser.add_argument('--jobs', type=int, required=True)
        parser.add_argument('--timeout', type=int, default=20)
        return worker(parser.parse_args())
    import splitlib
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('cur')
    parser.add_argument('parent')
    parser.add_argument('task')
    splitlib.add_common_args(parser)
    parser.add_argument('--tests', action='store_true', help="also use the cur repo's tests/*.c (need a printing main)")
    parser.add_argument('--modes', default='default,nonarrow',
                        help='comma list of %s (default: %%(default)s)' % '/'.join(ALL_MODES))
    parser.add_argument('--timeout', type=int, default=20, help='seconds for each host/ntvcm run (default 20)')
    parser.add_argument('--keep-same-wrong', metavar='DIR',
                        help='copy every SAME-WRONG source to DIR as <task>x<nn>-<name>.c')
    args = parser.parse_args()
    extras = splitlib.check_common(parser, args)
    modes = args.modes.split(',')
    if not modes or any(m not in ALL_MODES for m in modes) or len(set(modes)) != len(modes):
        parser.error('--modes wants distinct names from %s' % ','.join(ALL_MODES))
    cur, parent = os.path.realpath(args.cur), os.path.realpath(args.parent)
    if cur == parent:
        parser.error('current and parent repo are the same directory')
    for repo in (cur, parent):
        if not os.path.isdir(os.path.join(repo, 'tests')):
            parser.error('%s is not a dcc repo' % repo)
    if not extras and not args.tests:
        parser.error('give at least one --extra DIR (or --tests)')

    def usable(conf):
        proc = splitlib.ssh_check(conf, 'command -v clang >/dev/null || echo "no clang"; '
                                        '[ -x "$HOME/GitHub/ntvcm/ntvcm" ] || command -v ntvcm >/dev/null || echo "no ntvcm"')
        return proc.stdout.strip().replace('\n', ', ') or (None if proc.returncode == 0 else 'check failed')

    confs, claims = splitlib.select_hosts(parser, args, usable)
    files = splitlib.c_files(extras)
    if args.tests:
        tdir = os.path.join(cur, 'tests')
        files += [os.path.join(tdir, n) for n in sorted(os.listdir(tdir)) if n.endswith('.c')]
    if not files:
        parser.error('no .c files found')
    shares, weights, basis = splitlib.split_files(files, confs, WINDOW, cur)
    hosts = [splitlib.SplitHost(c, cur, args.task, 'oracle', {'cur': cur, 'parent': parent},
                                [os.path.join(HERE, 'oraclesplit.py')], extras) for c in confs]
    total = sum(weights)
    for host, share in zip(hosts, shares):
        host.files = share
    print('ORACLE (%s weights): %d files x %d modes x 2 trees; ' % (basis, len(files), len(modes))
          + ' '.join('%s %d files (w=%.1f, %.0f%%)' % (h.name, len(h.files), w, 100 * w / total)
                     for h, w in zip(hosts, weights)), flush=True)
    if args.dry_run:
        return 0
    exports = ''.join('export %s; ' % pair for pair in args.env)

    def work(host):
        try:
            host.prepare()
            listing = host.root + '/oracle.list'
            host.write_list(listing, ''.join(host.hostpath(f) + '\n' for f in host.files))
            driver = 'python3 %s --worker --list %s --cur %s --parent %s --jobs %d --modes %s --timeout %d --work %s' % (
                host.script(os.path.join(HERE, 'oraclesplit.py')), listing, host.tree('cur'), host.tree('parent'),
                host.jobs, ','.join(modes), args.timeout, host.root + '/work')
            rc, secs, text = host.run_driver(driver, exports)
            host.result = {'rc': rc, 'secs': secs, 'text': text, 'done': 'done' in text.splitlines()}
        except Exception as exc:
            host.error = str(exc)

    start = time.time()
    splitlib.run_hosts(hosts, work)

    ok, records, noracle = True, {}, {}
    for host in hosts:
        res = host.result
        if host.error:
            ok = False
            print('HOST %s: %s' % (host.name, host.error))
        elif res:
            rec, nor, _ = parse_records(res['text'])
            records.update(rec)
            noracle.update(nor)
            if res['rc'] or not res['done']:
                ok = False
                print('HOST %s: worker failed rc=%d' % (host.name, res['rc']))
                for line in res['text'].splitlines()[-6:]:
                    print('    [%s] %s' % (host.name, line[:200]))
    rows, moddiv = analyze(records, modes)
    lines, table, blocking = report(rows, moddiv, noracle, modes)
    for line in lines:
        print(line)
    for line in table:
        print(line)
    for host in hosts:
        if host.result:
            print('    %s %d files %ds rc=%d' % (host.name, len(host.files), host.result['secs'], host.result['rc']))
    tsv = os.path.join(cur, 'build', 'oraclesplit', args.task + '.tsv')
    write_tsv(tsv, rows)
    kept = keep_same_wrong(rows, os.path.realpath(args.keep_same_wrong), args.task) if args.keep_same_wrong else []
    if kept:
        print('kept %d SAME-WRONG source(s) in %s' % (len(kept), args.keep_same_wrong))
    missing = len(files) * len(modes) - len(rows) - len(modes) * len(noracle)
    if ok and missing:
        ok = False
        print('ORACLE: %d (file, mode) results are missing from the host logs' % missing)
    if ok:
        for host in hosts:
            host.cleanup()
    usable_files = len(files) - len(noracle)
    secs = time.time() - start
    if ok and not blocking and usable_files:
        print('ORACLE PASS: %d files (%d NOORACLE) x %d modes (%ds; tsv %s)' % (
            len(files), len(noracle), len(modes), secs, tsv))
        return 0
    print('ORACLE FAIL: %d blocking%s%s (%ds; tsv %s)' % (blocking, '' if ok else ', host errors',
                                                          '' if usable_files else ', no file had an oracle', secs, tsv))
    return 1


if __name__ == '__main__':
    sys.exit(main())
