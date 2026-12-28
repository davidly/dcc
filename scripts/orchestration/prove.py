#!/usr/bin/env python3
"""prove.py <worktree> <parent-worktree> <task> --type fix|refactor [--focus app1,app2] [--fuzz BLK1,BLK2,FLT,FRONT]
           [--env-runs 'NAME=V[;NAME=V]'] [--extra DIR ...] [--deadcode] [--base main] [--resume] [--dry-run] [--keep-going] [--selftest]

The worker's proof pipeline as ONE command. Every step is a call of the existing tool (nothing is reimplemented), the heavy
ones strictly one after the other; each step is recorded in <worktree>/build/prove/<task>.json as
{step, sha, result, secs, log, evidence} (log: <worktree>/build/prove/<task>-<step>.log). The first failing step stops the run
(--keep-going runs the rest). --resume skips every step that is already recorded PASS for the SAME HEAD sha (the `pre` step is
always redone); a new commit changes the sha, so nothing stale is reused. Steps, in order:
  pre       tree clean (build/ ignored), --base (default main) an ancestor of HEAD, ./dcc built from HEAD (its --version
            names the HEAD sha; otherwise `python3 scripts/build-dcc.py --skip-debug-host --jobs 4` is run first)
  gate      gate-auto.py <wt> <task> full [--focus apps], then build/gate/history.txt must hold `<HEAD sha> full PASS clean`
  rg        rgsplit.py <wt> <parent> <task> --leak-check; then one run per --env-runs entry (`;` separates runs, `,` separates the
            variables of one run; default `DCC_BIND_AUDIT=1`; --env-runs '' for none) as `--env NAME=V` (task <task>-e<N>),
            then (with --extra DIR..) `--extra DIR.. --no-tests --leak-check` (task <task>-x). --type refactor: any DIFF/LEAK
            fails. --type fix: the DIFF lines are listed (evidence `DIFF n`), the step passes and the worker classifies them;
            LEAK, host errors and a non-RG exit always fail.
  fuzz      (with --fuzz) fuzzsplit.py <wt> <task> <windows>; every window's tally line (`BLK1 200 programs: ok 160, ...`) must
            match prove-parent-tallies.json (next to this script: per window the programs and, per label, the allowed
            [min, max]; BLK1 ok 171-173 + 0-1 INVALID / 27-29 limit-only, BLK2 182-184 ok / 16-18 limit-only, FLT 118 ok / 2 INVALID,
            FRONT 34 ok); an unknown label (WRONG, MISMATCH, ...) or a count outside its range fails
  perf      `git diff <base>...HEAD -- tests/perf_baselines.csv` has no removed/changed (`-`) line; the appended rows are listed
  deadcode  (with --deadcode) deadcode.sh <wt> count <= 103
  verify    verify-batch.py check <wt> [--base B] [--deadcode], last
Writes $DCC_ORCH_HOME/reports/<task>-proof.md (default ~/dcc-plan/reports; table: step, result, secs, sha, evidence, log) and prints
`PROOF PASS|FAIL <task> head=<sha8> steps=<passed>/<total>` plus, on PASS, the DONE-line fragment
`full-gate=PASS@<sha8> fuzz=<tallies> perf-rows-changed=0`. Exit 0 only on PASS. --dry-run prints the plan and the commands only.
Tools are taken from this script's directory.
"""
import argparse
import json
import os
import re
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
PLAN = os.environ.get('DCC_ORCH_HOME') or os.path.expanduser('~/dcc-plan')
TALLIES = os.path.join(HERE, 'prove-parent-tallies.json')
REPORTS = os.path.join(PLAN, 'reports')
DEAD_LIMIT = 103
WINDOWS = ('BLK1', 'BLK2', 'FLT', 'FRONT')
DEFAULT_ENV_RUNS = 'DCC_BIND_AUDIT=1'


def tool(name):
    path = os.path.join(HERE, name)
    if os.path.exists(path):
        return path
    raise SystemExit('prove: tool %s not found in %s' % (name, HERE))


# ---------------------------------------------------------------- pure functions
def parse_env_runs(text):
    """'A=1;B=2,C=3' -> [['A=1'], ['B=2', 'C=3']]; ValueError for a malformed variable."""
    runs = []
    for part in text.split(';'):
        part = part.strip()
        if not part:
            continue
        pairs = [p.strip() for p in part.split(',') if p.strip()]
        for pair in pairs:
            if not re.fullmatch(r'[A-Za-z_][A-Za-z0-9_]*=[A-Za-z0-9_.:/=+-]*', pair):
                raise ValueError('--env-runs wants NAME=VALUE, got %r' % pair)
        runs.append(pairs)
    return runs


def parse_tallies(text):
    """fuzzsplit.py output -> {window: {'programs': n, label: n}} from the `WINDOW [prefix ]N programs: label n, ...` lines.
    The frontend programs that run along with another window are kept apart, as `WINDOW frontend`."""
    out = {}
    for line in text.splitlines():
        match = re.match(r'^(BLK1|BLK2|FLT|FRONT) (?:(\S+) )?(\d+) programs: (.*)$', line)
        if not match:
            continue
        window, prefix, programs, labels = match.groups()
        if prefix and window != 'FRONT':
            window += ' ' + prefix
        counts = out.setdefault(window, {'programs': 0})
        counts['programs'] += int(programs)
        for item in labels.split(', '):
            label, _, number = item.rpartition(' ')
            if number.isdigit():
                counts[label] = counts.get(label, 0) + int(number)
    return out


def compare_tallies(got, parent, windows):
    """-> list of problems (empty when every window matches the parent table)."""
    problems = []
    for window in windows:
        want = parent.get(window)
        have = got.get(window)
        if want is None:
            problems.append('%s: no parent tally in prove-parent-tallies.json' % window)
        elif have is None:
            problems.append('%s: no tally line in the fuzzsplit output' % window)
        else:
            if have['programs'] != want['programs']:
                problems.append('%s: %d programs, parent %d' % (window, have['programs'], want['programs']))
            for label, count in sorted(have.items()):
                if label == 'programs':
                    continue
                low, high = want['counts'].get(label, [0, 0])
                if not low <= count <= high:
                    problems.append('%s: %s %d outside the parent range %d-%d' % (window, label, count, low, high))
            for label, (low, _) in want['counts'].items():
                if low > have.get(label, 0):
                    problems.append('%s: %s %d below the parent minimum %d' % (window, label, have.get(label, 0), low))
        for name, counts in got.items():
            if name.startswith(window + ' ') and counts.get('ok', 0) != counts['programs']:
                problems.append('%s: %d of %d programs ok' % (name, counts.get('ok', 0), counts['programs']))
    return problems


def tally_text(got, windows):
    """Compact form for the DONE line: BLK1:ok160,limit-only39 FLT:ok118,INVALID2"""
    parts = []
    for window in windows:
        counts = got.get(window, {})
        parts.append('%s:%s' % (window, ','.join('%s%d' % (k, v) for k, v in sorted(
            counts.items(), key=lambda kv: (kv[0] != 'ok', kv[0])) if k != 'programs')))
    return ' '.join(parts)


def history_ok(lines, sha):
    """The history line for `sha` (any abbreviation >= 7) that says `full PASS clean`, or None. The latest line for that sha
    and tier decides: a later FAIL/DIRTY cancels an earlier pass."""
    verdict = None
    for line in lines:
        fields = line.split()
        if len(fields) >= 4 and len(fields[0]) >= 7 and sha.startswith(fields[0]) and fields[1] == 'full':
            verdict = line.strip() if fields[2:4] == ['PASS', 'clean'] else None
    return verdict


def perf_rows(diff_text):
    """git diff -U0 text of perf_baselines.csv -> (removed lines, appended rows)."""
    lines = diff_text.splitlines()
    removed = [l for l in lines if l.startswith('-') and not l.startswith('---')]
    added = [l[1:] for l in lines if l.startswith('+') and not l.startswith('+++')]
    return removed, added


def rg_verdict(text, rc, kind):
    """(result, evidence) of one rgsplit run. kind: 'fix' lists DIFFs and passes; 'refactor' fails on any."""
    diffs = [l for l in text.splitlines() if l.startswith('DIFF ')]
    leaks = [l for l in text.splitlines() if l.startswith('LEAK ')]
    final = [l for l in text.splitlines() if l.startswith(('RG PASS', 'RG FAIL'))]
    last = final[-1] if final else 'no RG line (rc %d)' % rc
    if rc == 0 and last.startswith('RG PASS'):
        return 'PASS', last[:150]
    host_errors = ', host errors' in last or not final or any(l.startswith('HOST ') for l in text.splitlines())
    if kind == 'fix' and diffs and not leaks and not host_errors:
        return 'PASS', 'DIFF %d (to classify): %s' % (len(diffs), '; '.join(d[5:] for d in diffs[:3]))
    return 'FAIL', '%d DIFF, %d LEAK%s: %s' % (len(diffs), len(leaks), ', host errors' if host_errors else '', last[:120])


def load_records(path):
    try:
        with open(path) as handle:
            return json.load(handle)
    except (OSError, ValueError):
        return []


def resumable(records, step, sha):
    return any(r['step'] == step and r['sha'] == sha and r['result'] == 'PASS' for r in records)


def selftest():
    failures = []

    def check(name, got, want):
        if got != want:
            failures.append(name)
            print('FAIL %s: got %r want %r' % (name, got, want))

    check('env runs', parse_env_runs('A=1;B=2,C=3'), [['A=1'], ['B=2', 'C=3']])
    check('env runs empty', parse_env_runs(''), [])
    try:
        parse_env_runs('A B')
        check('env bad', 0, 1)
    except ValueError:
        pass
    out = 'BLK1 200 programs: INVALID 1, limit-only 39, ok 160\n    local 10 seeds\nFRONT frontend 34 programs: ok 34\n'
    got = parse_tallies(out)
    check('tally parse', got, {'BLK1': {'programs': 200, 'INVALID': 1, 'limit-only': 39, 'ok': 160},
                               'FRONT': {'programs': 34, 'ok': 34}})
    parent = {'BLK1': {'programs': 200, 'counts': {'ok': [160, 162], 'INVALID': [0, 1], 'limit-only': [37, 39]}},
              'FRONT': {'programs': 34, 'counts': {'ok': [34, 34]}}, 'FLT': {'programs': 120, 'counts': {}}}
    check('tally ok', compare_tallies(got, parent, ['BLK1', 'FRONT']), [])
    bad = {'BLK1': {'programs': 200, 'ok': 158, 'limit-only': 39, 'WRONG': 3}}
    check('tally bad', len(compare_tallies(bad, parent, ['BLK1'])), 3)
    along = parse_tallies(out + 'BLK1 frontend 51 programs: ok 51\n')
    check('tally frontend', compare_tallies(along, parent, ['BLK1']), [])
    along = parse_tallies(out + 'BLK1 frontend 51 programs: ok 50, WRONG 1\n')
    check('tally frontend bad', len(compare_tallies(along, parent, ['BLK1'])), 1)
    check('tally missing', len(compare_tallies({}, parent, ['FLT'])), 1)
    check('tally text', tally_text(got, ['BLK1']), 'BLK1:ok160,INVALID1,limit-only39')
    hist = ['abc1234 full PASS clean 2026-01-01', 'abc1234 fast PASS clean x', 'ffff111 full PASS clean x']
    check('history pass', history_ok(hist, 'abc12345678901234567890'), hist[0])
    check('history none', history_ok(hist, 'eee1234567'), None)
    check('history later fail', history_ok(hist + ['abc1234 full FAIL clean y'], 'abc1234567'), None)
    check('history dirty', history_ok(['abc1234 full PASS DIRTY y'], 'abc1234567'), None)
    removed, added = perf_rows('--- a\n+++ b\n+row1,2\n+row2,3\n-old,1\n')
    check('perf', (len(removed), added), (1, ['row1,2', 'row2,3']))
    check('rg pass', rg_verdict('RG PASS: 5 files', 0, 'refactor')[0], 'PASS')
    fail = 'DIFF tests/a.c plain mac\nRG FAIL: 1 difference(s) in 5 files'
    check('rg refactor diff', rg_verdict(fail, 1, 'refactor')[0], 'FAIL')
    check('rg fix diff', rg_verdict(fail, 1, 'fix')[0], 'PASS')
    check('rg fix leak', rg_verdict('LEAK a.c plain\n' + fail, 1, 'fix')[0], 'FAIL')
    check('rg fix host error', rg_verdict(fail.replace('files', 'files, host errors') + '\nHOST x: boom', 1, 'fix')[0], 'FAIL')
    check('rg no line', rg_verdict('crash', 2, 'fix')[0], 'FAIL')
    recs = [{'step': 'gate', 'sha': 'a', 'result': 'PASS'}, {'step': 'rg', 'sha': 'a', 'result': 'FAIL'}]
    check('resume', (resumable(recs, 'gate', 'a'), resumable(recs, 'gate', 'b'), resumable(recs, 'rg', 'a')),
          (True, False, False))
    print('selftest: %s' % ('FAIL' if failures else 'ok'))
    return 1 if failures else 0


# ---------------------------------------------------------------- the pipeline
def git(wt, *args):
    proc = subprocess.run(['git', '-C', wt] + list(args), capture_output=True, text=True)
    return proc.returncode, proc.stdout


class Prove:
    def __init__(self, args):
        self.args = args
        self.wt = os.path.realpath(args.worktree)
        self.parent = os.path.realpath(args.parent)
        self.task = args.task
        self.dir = os.path.join(self.wt, 'build', 'prove')
        self.json = os.path.join(self.dir, self.task + '.json')
        self.sha = git(self.wt, 'rev-parse', 'HEAD')[1].strip()
        self.records = load_records(self.json) if args.resume else []
        self.tallies = {}
        self.extra = {}
        self.env_runs = parse_env_runs(args.env_runs)
        self.windows = [w for w in args.fuzz.split(',') if w] if args.fuzz else []
        self.focus = args.focus

    def plan(self):
        """[(step, description, callable-name)] in execution order."""
        a = self.args
        steps = [('pre', 'tree clean, %s ancestor of HEAD, ./dcc built from HEAD' % a.base, self.step_pre),
                 ('gate', 'gate-auto.py %s %s full%s; history `full PASS clean`' % (self.wt, self.task,
                                                                               ' ' + self.focus if self.focus else ''), self.step_gate),
                 ('rg', 'rgsplit.py %s %s %s --leak-check' % (self.wt, self.parent, self.task), self.step_rg)]
        for i, run in enumerate(self.env_runs, 1):
            steps.append(('rg-e%d' % i, 'rgsplit.py ... %s-e%d %s --leak-check' % (self.task, i, ' '.join('--env ' + r for r in run)),
                          lambda i=i: self.step_rg_env(i)))
        if a.extra:
            steps.append(('rg-x', 'rgsplit.py ... %s-x %s --no-tests --leak-check' % (
                self.task, ' '.join('--extra ' + e for e in a.extra)), self.step_rg_extra))
        if self.windows:
            steps.append(('fuzz', 'fuzzsplit.py %s %s %s; tallies vs prove-parent-tallies.json' % (
                self.wt, self.task, ' '.join(self.windows)), self.step_fuzz))
        steps.append(('perf', 'no `-` line in tests/perf_baselines.csv %s...HEAD' % a.base, self.step_perf))
        if a.deadcode:
            steps.append(('deadcode', 'deadcode.sh <= %d entries' % DEAD_LIMIT, self.step_deadcode))
        steps.append(('verify', 'verify-batch.py check %s%s' % (self.wt, ' --deadcode' if a.deadcode else ''), self.step_verify))
        return steps

    def log_path(self, step):
        return os.path.join(self.dir, '%s-%s.log' % (self.task, step))

    def call(self, step, argv, timeout, env=None):
        """Run a tool, its output to the step log; returns (rc, text)."""
        env = dict(os.environ, **(env or {}))
        with open(self.log_path(step), 'w') as log:
            log.write('$ %s\n' % ' '.join(argv))
            log.flush()
            try:
                proc = subprocess.run(['timeout', '-k', '10', str(timeout)] + argv, stdin=subprocess.DEVNULL, stdout=log,
                                      stderr=subprocess.STDOUT, env=env, cwd=self.wt)
                rc = proc.returncode
            except KeyboardInterrupt:
                rc = 130
        with open(self.log_path(step), errors='replace') as handle:
            text = handle.read()
        return rc, text

    # each step returns (result, evidence)
    def step_pre(self):
        _, status = git(self.wt, 'status', '--porcelain')
        dirty = [l for l in status.splitlines() if 'build/' not in l.split(' ', 2)[-1] and not l.startswith('?? build')]
        if dirty:
            return 'FAIL', '%d uncommitted path(s): %s' % (len(dirty), dirty[0])
        rc, _ = git(self.wt, 'merge-base', '--is-ancestor', self.args.base, 'HEAD')
        if rc:
            return 'FAIL', '%s is not an ancestor of HEAD: rebase first' % self.args.base
        short = self.sha[:7]
        version = ''
        if os.access(os.path.join(self.wt, 'dcc'), os.X_OK):
            version = subprocess.run([os.path.join(self.wt, 'dcc'), '--version'], capture_output=True, text=True).stdout
        if short in version:
            return 'PASS', 'clean, %s is an ancestor, ./dcc is %s' % (self.args.base, version.strip().split()[-1])
        env = {'PATH': os.path.expanduser('~/GitHub/ntvcm') + ':' + os.environ['PATH']}
        rc, text = self.call('pre', ['python3', 'scripts/build-dcc.py', '--skip-debug-host', '--jobs', '4'], 1800, env)
        if rc:
            return 'FAIL', 'rebuild of ./dcc failed rc=%d' % rc
        version = subprocess.run([os.path.join(self.wt, 'dcc'), '--version'], capture_output=True, text=True).stdout
        if short not in version:
            return 'FAIL', './dcc --version %r does not name %s after the rebuild' % (version.strip(), short)
        return 'PASS', 'clean, %s is an ancestor, rebuilt ./dcc (%s)' % (self.args.base, version.strip().split()[-1])

    def step_gate(self):
        argv = [sys.executable, tool('gate-auto.py'), self.wt, self.task, 'full'] + ([self.focus] if self.focus else [])
        rc, text = self.call('gate', argv, 5400)
        history = os.path.join(self.wt, 'build', 'gate', 'history.txt')
        try:
            with open(history) as handle:
                line = history_ok(handle.readlines(), self.sha)
        except OSError:
            line = None
        last = [l for l in text.splitlines() if l.startswith('gate-auto:')][-1:] or ['(no gate-auto line)']
        if rc or not line:
            return 'FAIL', 'gate rc=%d, %s; history %s' % (rc, last[0][:100], line or 'has no `full PASS clean` for %s' % self.sha[:8])
        return 'PASS', line[:110]

    def rg(self, step, task, extra_args, env_args=()):
        argv = [sys.executable, tool('rgsplit.py'), self.wt, self.parent, task, '--leak-check'] + list(extra_args)
        for pair in env_args:
            argv += ['--env', pair]
        rc, text = self.call(step, argv, 7200)
        return rg_verdict(text, rc, self.args.type)

    def step_rg(self):
        return self.rg('rg', self.task, [])

    def step_rg_env(self, i):
        return self.rg('rg-e%d' % i, '%s-e%d' % (self.task, i), [], self.env_runs[i - 1])

    def step_rg_extra(self):
        extra = []
        for directory in self.args.extra:
            extra += ['--extra', os.path.realpath(directory)]
        return self.rg('rg-x', self.task + '-x', extra + ['--no-tests'])

    def step_fuzz(self):
        argv = [sys.executable, tool('fuzzsplit.py'), self.wt, self.task] + self.windows
        rc, text = self.call('fuzz', argv, 14400)
        self.tallies = parse_tallies(text)
        with open(TALLIES) as handle:
            parent = json.load(handle)
        problems = compare_tallies(self.tallies, parent, self.windows)
        compact = tally_text(self.tallies, self.windows)
        if rc or problems:
            return 'FAIL', 'fuzzsplit rc=%d%s; %s' % (rc, '; ' + '; '.join(problems[:3]) if problems else '', compact)
        return 'PASS', compact

    def step_perf(self):
        _, diff = git(self.wt, 'diff', '-U0', '%s...HEAD' % self.args.base, '--', 'tests/perf_baselines.csv')
        removed, added = perf_rows(diff)
        with open(self.log_path('perf'), 'w') as handle:
            handle.write(diff)
        self.perf_changed = len(removed)
        if removed:
            return 'FAIL', '%d removed/changed row(s): %s' % (len(removed), removed[0][:80])
        return 'PASS', '0 changed, %d appended%s' % (len(added), ': ' + ' '.join(r.split(',')[0] for r in added[:6]) if added else '')

    def step_deadcode(self):
        out = os.path.join(self.dir, '%s-deadcode.txt' % self.task)
        rc, text = self.call('deadcode', [tool('deadcode.sh'), self.wt, out], 1800)
        match = re.search(r'deadcode: (\d+) entries', text)
        if rc or not match:
            return 'FAIL', 'deadcode.sh rc=%d: %s' % (rc, text[-100:].strip())
        count = int(match.group(1))
        return ('PASS' if count <= DEAD_LIMIT else 'FAIL'), '%d entries (limit %d), list %s' % (count, DEAD_LIMIT, out)

    def step_verify(self):
        argv = [sys.executable, tool('verify-batch.py'), 'check', self.wt, '--base', self.args.base] + (
            ['--deadcode'] if self.args.deadcode else [])
        rc, text = self.call('verify', argv, 3600)
        final = [l for l in text.splitlines() if l.startswith('VERIFY')][-1:] or ['no VERIFY line']
        return ('PASS' if rc == 0 and final[0] == 'VERIFY OK' else 'FAIL'), final[0][:140]

    def record(self, step, result, secs, evidence):
        self.records = [r for r in self.records if r['step'] != step]
        self.records.append({'step': step, 'sha': self.sha, 'result': result, 'secs': round(secs, 1),
                             'log': '' if result == 'SKIP' else self.log_path(step), 'evidence': evidence})
        with open(self.json, 'w') as handle:
            json.dump(self.records, handle, indent=1)

    def run(self):
        steps = self.plan()
        os.makedirs(self.dir, exist_ok=True)
        passed, failed, skipped = 0, [], []
        self.perf_changed = 0
        for step, _, func in steps:
            if failed and not self.args.keep_going:
                skipped.append(step)
                continue
            if step != 'pre' and self.args.resume and resumable(self.records, step, self.sha):
                old = [r for r in self.records if r['step'] == step][0]
                print('STEP %-9s PASS (resumed: recorded for %s, %ss) %s' % (step, self.sha[:8], old['secs'], old['evidence']), flush=True)
                passed += 1
                if step == 'fuzz':
                    self.tallies = parse_tallies(open(old['log'], errors='replace').read()) if os.path.exists(old['log']) else {}
                continue
            start = time.time()
            print('STEP %-9s running ...' % step, flush=True)
            try:
                result, evidence = func()
            except Exception as exc:   # a broken step must not hide the others
                result, evidence = 'FAIL', 'tool error: %s' % exc
            secs = time.time() - start
            self.record(step, result, secs, evidence)
            print('STEP %-9s %s (%ds) %s' % (step, result, secs, evidence), flush=True)
            if result == 'PASS':
                passed += 1
            else:
                failed.append(step)
        for step in skipped:
            self.record(step, 'SKIP', 0, 'not run: %s failed' % failed[0])
        return steps, passed, failed

    def report(self, steps, passed, failed):
        total = len(steps)
        ok = not failed and passed == total
        os.makedirs(REPORTS, exist_ok=True)
        path = os.path.join(REPORTS, self.task + '-proof.md')
        with open(path, 'w') as handle:
            handle.write('# Proof %s: %s (%s %s)\n\nhead %s, parent %s, type %s, %s\n\n' % (
                'PASS' if ok else 'FAIL', self.task, self.wt, self.sha[:8], self.sha, self.parent, self.args.type,
                time.strftime('%Y-%m-%d %H:%M:%S')))
            handle.write('| step | result | secs | sha | evidence | log |\n|---|---|---|---|---|---|\n')
            for step, _, _ in steps:
                rec = [r for r in self.records if r['step'] == step]
                if rec:
                    r = rec[0]
                    handle.write('| %s | %s | %s | %s | %s | %s |\n' % (
                        step, r['result'], r['secs'], r['sha'][:8], r['evidence'].replace('|', '/'), r['log']))
            handle.write('\n`steps=%d/%d`\n' % (passed, total))
        line = 'PROOF %s %s head=%s steps=%d/%d' % ('PASS' if ok else 'FAIL', self.task, self.sha[:8], passed, total)
        print(line)
        if ok:
            print('DONE-fragment: full-gate=PASS@%s fuzz=%s perf-rows-changed=0' % (
                self.sha[:8], tally_text(self.tallies, self.windows) if self.windows else 'none'))
        else:
            print('failed: %s (report %s)' % (', '.join(failed) or 'incomplete', path))
        return 0 if ok else 1


def main():
    if '--selftest' in sys.argv:
        return selftest()
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('worktree')
    parser.add_argument('parent')
    parser.add_argument('task')
    parser.add_argument('--type', required=True, choices=('fix', 'refactor'))
    parser.add_argument('--focus', default='')
    parser.add_argument('--fuzz', default='', help='comma list of BLK1,BLK2,FLT,FRONT')
    parser.add_argument('--env-runs', default=DEFAULT_ENV_RUNS, help="default %(default)s; '' for none")
    parser.add_argument('--extra', action='append', default=[], metavar='DIR')
    parser.add_argument('--deadcode', action='store_true')
    parser.add_argument('--base', default='main')
    parser.add_argument('--resume', action='store_true')
    parser.add_argument('--dry-run', action='store_true')
    parser.add_argument('--keep-going', action='store_true')
    args = parser.parse_args()
    if not re.fullmatch(r'[A-Za-z0-9_-]+', args.task):
        parser.error('task must be letters, digits, dash or underscore')
    for tree in (args.worktree, args.parent):
        if not os.path.isdir(os.path.join(tree, 'tests')):
            parser.error('%s is not a dcc worktree' % tree)
    try:
        parse_env_runs(args.env_runs)
    except ValueError as exc:
        parser.error(str(exc))
    bad = [w for w in args.fuzz.split(',') if w and w not in WINDOWS]
    if bad:
        parser.error('--fuzz windows are %s, got %s' % (','.join(WINDOWS), bad))
    for directory in args.extra:
        if not os.path.isdir(directory):
            parser.error('--extra %s is not a directory' % directory)
    prove = Prove(args)
    if args.dry_run:
        print('PROVE plan for %s (head %s, type %s, parent %s):' % (prove.task, prove.sha[:8], args.type, prove.parent))
        for step, text, _ in prove.plan():
            print('  %-9s %s' % (step, text))
        print('  report    %s/%s-proof.md; records %s' % (REPORTS, prove.task, prove.json))
        return 0
    steps, passed, failed = prove.run()
    return prove.report(steps, passed, failed)


if __name__ == '__main__':
    sys.exit(main())
