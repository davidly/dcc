#!/usr/bin/env python3
"""sansplit.py <cur-repo> <task> [--extra DIR ...] [--tests] [--modes "plain: g:-g gline:-gline nonarrow:-fno-narrow"]
              [--leaks] [--keep] [--timeout S] [--env N=V] [--hosts a,b] [--dry-run] [--no-probe] [--selftest]

The sanitizer sweep: builds the compiler of <cur-repo> under ASan+UBSan on every host and compiles every .c of the
corpus in every mode, reporting each sanitizer finding. The build is a COPY of the tree (rsynced to
~/dcc-sync-orch-san-<task>/cur on remote hosts, <cur-repo>/build/san-<task>/cur on local), so the plain ./dcc of the
repository is never touched:
  CFLAGS="-std=c11 -w -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all"
  python3 scripts/build-dcc.py --skip-debug-host --no-static --jobs N
Compiles run as `<sanitized dcc> -I. -I<file dir> <mode options> <file> -o <scratch>.mac` in the tree copy with
ASAN_OPTIONS=detect_leaks=0:abort_on_error=0 (--leaks: detect_leaks=1 for LeakSanitizer) and UBSAN_OPTIONS=print_stacktrace=1,
a timeout of --timeout seconds (default 600; a sanitizer build is slow). The corpus is every .c below each --extra DIR
and with --tests the repo's tests/*.c, tests/diagnostics/*.c and tests/mir-clobber/*.c. --modes is as in rgsplit.py
(`tag:options[@NAME=V,...]`, default `plain: g:-g gline:-gline nonarrow:-fno-narrow`; the @ part adds environment to
that mode, e.g. `audit:@DCC_BIND_AUDIT=1`). --env NAME=VALUE (repeatable) is exported to every compile.
A finding is a compile whose stderr has `AddressSanitizer`, `runtime error:` or `LeakSanitizer`, or whose rc is a signal
(rc >= 128, i.e. 134 abort / 139 segv, or negative) or a timeout. rc 1 with an ordinary diagnostic is NOT a finding.
Output: `SAN <file> <mode> <first finding line>` per finding; then, de-duplicated by (top frame function, file:line of the
first stack frame inside the sources, else the report's own location), one line per distinct site
`SAN-SITE <count>x <function> <file:line> e.g. <file> <mode>`; then `SAN PASS: N compiles ...` (exit 0) or `SAN FAIL: ...`
(exit 1; also on host/build errors; 2 usage). Hosts: the fuzzsplit machinery (splitlib.py), `local` included, scratch dir
removed when every host finished rc=0 (unless --keep); every host builds its own sanitizer binary (nothing is copied between machines).
--selftest runs unit tests of the finding parser and of the aggregation, including a fixture compiler (dcc-fixture.sh).
Typical: sansplit.py ~/dcc-wt/cur S3p6 --extra ~/dcc-plan/probe/S3p5a/cr
"""
import argparse
import concurrent.futures
import os
import re
import signal
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_MODES = 'plain: g:-g gline:-gline nonarrow:-fno-narrow'
GLOBS = ('tests', 'tests/diagnostics', 'tests/mir-clobber')
SAN_CFLAGS = '-std=c11 -w -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all'
BUILD = ('export PATH=$HOME/GitHub/ntvcm:$PATH; CFLAGS="%s" python3 scripts/build-dcc.py --skip-debug-host '
         '--no-static --jobs %%d >build-san.log 2>&1 || { tail -n 15 build-san.log; exit 1; }' % SAN_CFLAGS)
WINDOW = 'SAN'
FINDING = re.compile(r'AddressSanitizer|runtime error:|LeakSanitizer')
FRAME = re.compile(r'#\d+ 0x[0-9a-f]+ in (\S+) (\S+?):(\d+)(?::\d+)?\s*$')


def parse_finding(rc, stderr, timed_out=False):
    """(first finding line, function, file:line) for a sanitizer finding, else None. rc: process return code."""
    lines = stderr.splitlines()
    first = next((l.strip() for l in lines if FINDING.search(l)), None)
    if first is None:
        if timed_out:
            return ('timeout', '-', '-')
        if rc is not None and (rc < 0 or rc >= 128):
            return ('rc=%d%s' % (rc, ' (segv)' if rc in (139, -11) else ' (abort)' if rc in (134, -6) else ''), '-', '-')
        return None
    frames = [m.groups() for m in map(FRAME.search, lines) if m]
    inside = [f for f in frames if re.search(r'(^|/)src/', f[1]) or f[1].endswith('.c')]
    chosen = (inside or frames or [None])[0]
    if chosen:
        return (first, chosen[0], '%s:%s' % (chosen[1], chosen[2]))
    found = re.match(r'(\S+?):(\d+)(?::\d+)?: runtime error', first)
    summary = next((l for l in lines if l.startswith('SUMMARY:')), '')
    func = re.search(r' in (\S+)\s*$', summary)
    if found:
        location = '%s:%s' % found.groups()
    else:
        loc = re.search(r'(\S+?):(\d+)(?::\d+)?(?: in |$)', summary)
        location = '%s:%s' % loc.groups() if loc else '-'
    return (first, func.group(1) if func else '-', location)


def site_key(path_line):
    """file:line -> key from the last `src/` on (hosts have other path prefixes), else the base name."""
    path, _, line = path_line.rpartition(':')
    if not path:
        return path_line
    cut = path.rfind('src/')
    return (path[cut:] if cut >= 0 else os.path.basename(path)) + ':' + line


def aggregate(findings):
    """findings: [(file, mode, first line, function, file:line)] -> sorted [(count, function, site, file, mode)]."""
    sites = {}
    for f, mode, first, func, loc in findings:
        entry = sites.setdefault((func, site_key(loc)), [0, f, mode])
        entry[0] += 1
    return sorted(((n, func, site, f, mode) for (func, site), (n, f, mode) in sites.items()),
                  key=lambda r: (-r[0], r[2], r[1]))


# ---------------------------------------------------------------- worker (runs on every host)
def run_cmd(argv, cwd=None, timeout=600, env=None):
    """(rc, stderr text, timed out); the whole process group is killed on timeout."""
    proc = subprocess.Popen(argv, cwd=cwd, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE,
                            start_new_session=True)
    try:
        _, err = proc.communicate(timeout=timeout)
        return proc.returncode, err.decode('utf-8', 'replace'), False
    except subprocess.TimeoutExpired:
        try:
            os.killpg(proc.pid, signal.SIGKILL)
        except OSError:
            pass
        _, err = proc.communicate()
        return None, err.decode('utf-8', 'replace'), True


def split_mode(spec):
    tag, _, rest = spec.partition(':')
    options, _, env = rest.partition('@')
    return tag, options.split() if options else [], dict(p.split('=', 1) for p in env.split(',') if p)


def sweep_task(compiler, tree, path, spec, base_env, work, timeout, index):
    """Compile one (file, mode) with the sanitizer compiler; returns (finding or None, rc, ms)."""
    tag, options, mode_env = split_mode(spec)
    out = os.path.join(work, 't%d.mac' % index)
    env = dict(base_env, **mode_env)
    start = time.time()
    rc, err, timed_out = run_cmd([compiler, '-I.', '-I' + os.path.dirname(path)] + options + [path, '-o', out],
                                 cwd=tree, timeout=timeout, env=env)
    if os.path.exists(out):
        os.remove(out)
    return parse_finding(rc, err, timed_out), rc, int((time.time() - start) * 1000)


def worker(args):
    with open(args.list) as handle:
        files = [l.rstrip('\n') for l in handle if l.strip()]
    os.makedirs(args.work, exist_ok=True)
    env = dict(os.environ, ASAN_OPTIONS='detect_leaks=%d:abort_on_error=0' % args.leaks,
               UBSAN_OPTIONS='print_stacktrace=1')
    for pair in args.env:
        name, _, value = pair.partition('=')
        env[name] = value
    modes = args.modes.split()
    tasks = [(f, m) for f in files for m in modes]
    compiler = args.compiler or os.path.join(args.cur, 'dcc')
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        futures = [pool.submit(sweep_task, compiler, args.cur, f, m, env, args.work, args.timeout, i)
                   for i, (f, m) in enumerate(tasks)]
        for (f, m), future in zip(tasks, futures):
            finding, rc, ms = future.result()
            tag = m.partition(':')[0]
            if finding:
                print('SAN\t%s\t%s\t%s\t%s\t%s' % (f, tag, finding[1], finding[2],
                                                   re.sub(r'[\t\r\n]+', ' ', finding[0])[:240]))
            print('TIME\t%d\t%s\t%s\t%s' % (ms, f, tag, rc), flush=True)
    print('done')
    return 0


# ---------------------------------------------------------------- controller
def parse_log(text):
    """-> (findings [(file, mode, first, func, loc)], compiles done)."""
    findings, done = [], 0
    for line in text.splitlines():
        parts = line.split('\t')
        if parts[0] == 'SAN' and len(parts) == 6:
            findings.append((parts[1], parts[2], parts[5], parts[3], parts[4]))
        elif parts[0] == 'TIME' and len(parts) == 5:
            done += 1
    return findings, done


def selftest():
    bad = []

    def check(name, got, want):
        if got != want:
            bad.append('%s: got %r want %r' % (name, got, want))

    ub = ("src/dcc/parse.c:812:17: runtime error: signed integer overflow\n"
          "    #0 0x5581 in parse_expr /home/x/src/dcc/parse.c:812:17\n    #1 0x5582 in main /home/x/src/dcc/main.c:40:5\n")
    check('ubsan', parse_finding(1, ub), ('src/dcc/parse.c:812:17: runtime error: signed integer overflow', 'parse_expr',
                                          '/home/x/src/dcc/parse.c:812'))
    asan = ("==1==ERROR: AddressSanitizer: heap-buffer-overflow on address 0x1\n"
            "    #0 0x1 in __interceptor_memcpy (/usr/lib/libasan.so+0x1)\n"
            "    #1 0x2 in grow_buf /home/x/src/dcc/buf.c:77:9\nSUMMARY: AddressSanitizer: x /home/x/src/dcc/buf.c:77:9 in grow_buf\n")
    got = parse_finding(1, asan)
    check('asan func', got[1:], ('grow_buf', '/home/x/src/dcc/buf.c:77'))
    check('asan first', got[0].endswith('heap-buffer-overflow on address 0x1'), True)
    check('no frames', parse_finding(1, 'a.c:5:3: runtime error: shift\n'), ('a.c:5:3: runtime error: shift', '-', 'a.c:5'))
    check('leak', parse_finding(23, '==1==ERROR: LeakSanitizer: detected memory leaks\n')[0][:25], '==1==ERROR: LeakSanitizer')
    check('diagnostic', parse_finding(1, 'x.c:3: error DCC-E1003: malformed\n'), None)
    check('clean', parse_finding(0, ''), None)
    check('segv', parse_finding(139, ''), ('rc=139 (segv)', '-', '-'))
    check('abort', parse_finding(134, 'boom\n'), ('rc=134 (abort)', '-', '-'))
    check('signal', parse_finding(-11, '')[0], 'rc=-11 (segv)')
    check('timeout', parse_finding(None, '', True), ('timeout', '-', '-'))
    check('rc2', parse_finding(2, 'usage\n'), None)
    check('site key', site_key('/home/x/src/dcc/buf.c:77'), 'src/dcc/buf.c:77')
    check('site key2', site_key('/other/prefix/src/dcc/buf.c:77'), 'src/dcc/buf.c:77')
    rows = aggregate([('a.c', 'plain', 'm', 'f', '/h1/src/x.c:5'), ('b.c', 'g', 'm', 'f', '/h2/src/x.c:5'),
                      ('c.c', 'g', 'm', 'h', '/h2/src/y.c:9')])
    check('aggregate', rows, [(2, 'f', 'src/x.c:5', 'a.c', 'plain'), (1, 'h', 'src/y.c:9', 'c.c', 'g')])
    # the fixture compiler end to end through the worker
    fixture = os.path.join(HERE, 'dcc-fixture.sh')
    import tempfile
    with tempfile.TemporaryDirectory(dir=HERE) as tmp:
        srcs = {}
        for name, text in (('ok', 'int main(void){return 0;}\n'), ('ub', '/* FIX_UBSAN */\n'), ('as', '/* FIX_ASAN */\n'),
                           ('sv', '/* FIX_SEGV */\n'), ('dg', '/* FIX_DIAG */\n')):
            srcs[name] = os.path.join(tmp, name + '.c')
            with open(srcs[name], 'w') as handle:
                handle.write(text)
        env = dict(os.environ)
        got = {n: sweep_task(fixture, tmp, p, 'plain:', env, tmp, 30, 0)[0] for n, p in srcs.items()}
        check('fixture ok', got['ok'], None)
        check('fixture diag', got['dg'], None)
        check('fixture ub', got['ub'][1:], ('parse_expr', '/home/x/src/dcc/parse.c:812'))
        check('fixture asan', got['as'][1:], ('grow_buf', '/home/x/src/dcc/buf.c:77'))
        check('fixture segv', got['sv'][0], 'rc=139 (segv)')
        check('mode env', split_mode('audit:-g -x@A=1,B=2'), ('audit', ['-g', '-x'], {'A': '1', 'B': '2'}))
        listing = os.path.join(tmp, 'list')
        with open(listing, 'w') as handle:
            handle.write(''.join(p + '\n' for p in srcs.values()))
        proc = subprocess.run([sys.executable, os.path.abspath(__file__), '--worker', '--list', listing, '--cur', tmp,
                               '--compiler', fixture, '--jobs', '2', '--modes', 'plain: g:-g', '--work',
                               os.path.join(tmp, 'w')], capture_output=True, text=True)
        findings, done = parse_log(proc.stdout)
        check('worker rc', proc.returncode, 0)
        check('worker done', done, 10)
        check('worker findings', sorted({(os.path.basename(f), m) for f, m, _, _, _ in findings}),
              [('as.c', 'g'), ('as.c', 'plain'), ('sv.c', 'g'), ('sv.c', 'plain'), ('ub.c', 'g'), ('ub.c', 'plain')])
        check('worker sites', sorted((r[0], r[1]) for r in aggregate(findings)), [(2, '-'), (2, 'grow_buf'), (2, 'parse_expr')])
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
        for name in ('list', 'cur', 'modes', 'work'):
            parser.add_argument('--' + name, required=True)
        parser.add_argument('--jobs', type=int, required=True)
        parser.add_argument('--timeout', type=int, default=600)
        parser.add_argument('--leaks', type=int, default=0)
        parser.add_argument('--compiler')
        parser.add_argument('--env', action='append', default=[])
        return worker(parser.parse_args())
    import splitlib
    import rgsplit
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('cur')
    parser.add_argument('task')
    splitlib.add_common_args(parser)
    parser.add_argument('--tests', action='store_true', help='also sweep tests/, tests/diagnostics and tests/mir-clobber')
    parser.add_argument('--modes', default=DEFAULT_MODES, help='tag:option[@NAME=V,..] words (default: %(default)s)')
    parser.add_argument('--timeout', type=int, default=600, help='seconds per compile (default 600)')
    parser.add_argument('--leaks', action='store_true', help='enable LeakSanitizer (detect_leaks=1)')
    parser.add_argument('--keep', action='store_true', help='keep the sanitizer build copies after a clean run')
    args = parser.parse_args()
    args.parent = None
    extras = splitlib.check_common(parser, args)
    modes = args.modes.split()
    try:
        tags = [rgsplit.parse_mode(m)[0] for m in modes]
    except ValueError as exc:
        parser.error(str(exc))
    if not modes or len(set(tags)) != len(tags):
        parser.error('--modes wants distinct tag:option words')
    cur = os.path.realpath(args.cur)
    if not os.path.isdir(os.path.join(cur, 'tests')):
        parser.error('%s is not a dcc repo' % cur)
    if not extras and not args.tests:
        parser.error('give at least one --extra DIR (or --tests)')

    files = splitlib.c_files(extras)
    if args.tests:
        for directory in GLOBS:
            base = os.path.join(cur, directory)
            files += [os.path.join(base, n) for n in sorted(os.listdir(base)) if n.endswith('.c')]
    if not files:
        parser.error('no .c files found')
    confs, claims = splitlib.select_hosts(parser, args)
    shares, weights, basis = splitlib.split_files(files, confs, WINDOW, cur)
    hosts = [splitlib.SplitHost(c, cur, args.task, 'san', {'cur': cur}, [os.path.join(HERE, 'sansplit.py')], extras,
                                build_cmd=BUILD, copy_local=True, require_built=False) for c in confs]
    for host, share in zip(hosts, shares):
        host.files = share
    total = sum(weights)
    print('SAN (%s weights): %d files x %d modes; ' % (basis, len(files), len(modes)) + ' '.join(
        '%s %d files (w=%.1f, %.0f%%)' % (h.name, len(h.files), w, 100 * w / total) for h, w in zip(hosts, weights)),
        flush=True)
    if args.dry_run:
        return 0

    def work(host):
        try:
            host.prepare()
            listing = host.root + '/san.list'
            host.write_list(listing, ''.join(host.hostpath(f) + '\n' for f in host.files))
            driver = ('python3 %s --worker --list %s --cur %s --jobs %d --modes %s --timeout %d --leaks %d --work %s %s'
                      % (host.script(os.path.join(HERE, 'sansplit.py')), listing, host.tree('cur'), host.jobs,
                         splitlib.shell_quote(' '.join(modes)), args.timeout, int(args.leaks), host.root + '/work',
                         ' '.join('--env ' + p for p in args.env)))
            rc, secs, text = host.run_driver(driver, poll=10)
            host.result = {'rc': rc, 'secs': secs, 'text': text, 'done': 'done' in text.splitlines()}
        except Exception as exc:
            host.error = str(exc)

    start = time.time()
    splitlib.run_hosts(hosts, work)

    ok, findings, compiles = True, [], 0
    for host in hosts:
        res = host.result
        if host.error:
            ok = False
            print('HOST %s: %s' % (host.name, host.error))
        elif res:
            found, count = parse_log(res['text'])
            findings += found
            compiles += count
            if res['rc'] or not res['done']:
                ok = False
                print('HOST %s: worker failed rc=%d' % (host.name, res['rc']))
                for line in res['text'].splitlines()[-6:]:
                    print('    [%s] %s' % (host.name, line[:200]))
    for f, mode, first, func, loc in sorted(findings):
        print('SAN %s %s %s' % (f, mode, first))
    sites = aggregate(findings)
    for count, func, site, f, mode in sites:
        print('SAN-SITE %dx %s %s e.g. %s %s' % (count, func, site, f, mode))
    for host in hosts:
        if host.result:
            print('    %s %d files %ds rc=%d' % (host.name, len(host.files), host.result['secs'], host.result['rc']))
    if ok and compiles != len(files) * len(modes):
        ok = False
        print('SAN: %d of %d compiles reported by the hosts' % (compiles, len(files) * len(modes)))
    if ok and not args.keep:
        for host in hosts:
            host.cleanup()
    secs = time.time() - start
    if ok and not findings:
        print('SAN PASS: %d compiles (%d files x %d modes), no sanitizer finding (%ds)' % (
            compiles, len(files), len(modes), secs))
        return 0
    print('SAN FAIL: %d finding(s) at %d site(s)%s (%ds; logs %s/build/sansplit)' % (
        len(findings), len(sites), '' if ok else ', host errors', secs, cur))
    return 1


if __name__ == '__main__':
    sys.exit(main())
