#!/usr/bin/env python3
"""rgsplit.py <cur-repo> <parent-repo> <task> [--modes "plain: g:-g c:-c audit:@NAME=V,..."] [--leak-check] [--stats]
             [--hosts a,b] [--env N=V] [--extra DIR] [--no-tests] [--dry-run] [--no-probe] [--selftest]

The RG check (raw-output regression): compile tests/*.c, tests/diagnostics/*.c and tests/mir-clobber/*.c with the
PARENT compiler and the CURRENT compiler in every mode (default `plain: g:-g gline:-gline stk:-fstack-check
nonarrow:-fno-narrow`) and compare the raw .MAC (minus the version line), stdout, stderr and exit code. Prints one
`DIFF <file> <mode> <mac|out|err|rc>` line per difference and exits 0 only if there is none and every host finished rc=0.
Usage: `python3 scripts/orchestration/rgsplit.py <cur-repo> <parent-repo> <task>` with both repos built git worktrees (./dcc);
add --modes "gline:-gline" for one mode, --dry-run to see the split. Exit 0 and `RG PASS` mean no DIFF line; a `DIFF
<file> <mode> <mac|out|err|rc>` line is one raw-output difference. Use stable worktrees only: the trees are rsynced.
The file list is split over every idle host of hosts.conf (hosts are probed and claimed exactly like fuzzsplit.py, and
--no-probe disables that), weighted by jobs x measured speed (window `RG` of hosts.stats.json, in file-compiles per
second per job; until every host has one the other windows' ratios, then hosts.conf, are used), so all hosts finish together.
Known very slow files (hosts.rgcost.json, learned from the TIME lines of rg-run.sh) are placed first on the fastest host.
Remote hosts get both trees rsynced to ~/dcc-sync-orch-rg-<task>/{cur,parent} and built there (nothing is copied between
machines: local is arm64); the comparison (bin/rg-run.sh) runs under /tmp/dcc-heavy.lock and is polled over ssh; logs go
to <cur-repo>/build/rgsplit/; the scratch dir is removed when every host finished rc=0 and kept otherwise.
--env NAME=VALUE (repeatable) exports a variable to BOTH compilers on every host, remote ones included (ssh does not
forward the caller's environment), e.g. --env DCC_BIND_AUDIT=1 to prove that an audited compile emits the same raw
output. Values are limited to [A-Za-z0-9_.,:/=+-].
--extra DIR (repeatable) adds every .c below DIR (absolute path, outside the repo) to the corpus: the directory is
rsynced to the remote hosts (.c/.h only) and each file is compiled with -I<its own directory>; DIFF lines show the local
path. --no-tests drops the tests corpus so only the --extra directories are compared (reviewer and hunt corpora). Runs
with --extra/--no-tests do not update the host speed stats or the straggler costs.

Per-mode environment: a mode word may end in `@NAME=V[,NAME=V...]` (no spaces; values [A-Za-z0-9_.:/=+-], no comma), e.g.
  --modes "plain: audit:@DCC_BIND_AUDIT=1 ver:@DCC_S3P4_VERIFY=1,DCC_S3P4_ABORT=1 g:-g@DCC_BIND_AUDIT=1"
The variables reach BOTH compilers of that mode only (rg-run.sh puts `env` in front of them); --env still applies to every
mode. Mode tags must be distinct. `-c` (module) is an ordinary mode: --modes "c:-c" compiles with `dcc -c f.c -o <x>.mac`
(dcc -c writes exactly the -o file, MAC text), so the .mac, stdout, stderr and rc are compared like any other mode.
--leak-check: rg-run.sh scans both raw .mac files of every task (on the host that holds them, only when the flag is on)
for the internal-name leak `#d<digit>` and prints `LEAK <file> <mode>` when the current output has more of them than the
parent's. Any LEAK fails the run (exit 1, `RG FAIL: ..., N leak(s)`).
--stats: per mode one line `STATS <mode>: files N identical N | rc cur 0:a 1:b other:c parent 0:a 1:b other:c | lines parent
P cur C net +D, larger L smaller S` and up to 10 `STATS <mode>: top +D <file> (P -> C)` lines (largest .mac line-count
changes), built from the `STAT <file> <mode> <parent_lines> <cur_lines> <parent_rc> <cur_rc>` lines rg-run.sh prints per
task. Printed after the DIFF lines; does not change the exit code. --selftest runs the unit tests of the pure functions
(mode parser, leak scanner incl. rg-run.sh --leak-test, stats summary) and exits 0 on `SELFTEST PASS`.
Exit codes: 0 RG PASS; 1 difference, leak or host error; 2 usage error.
"""
import argparse
import importlib.util
import json
import os
import re
import subprocess
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location('fuzzsplit', os.path.join(HERE, 'fuzzsplit.py'))
fz = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(fz)

WINDOW = 'RG'
DEFAULT_MODES = 'plain: g:-g gline:-gline stk:-fstack-check nonarrow:-fno-narrow'
GLOBS = ('tests', 'tests/diagnostics', 'tests/mir-clobber')
RG_RUN = os.path.join(HERE, 'rg-run.sh')
COSTS = os.path.join(fz.HOME, 'hosts.rgcost.json')   # file -> compile time in units of the host's mean file
SLOW_SECS = 15.0   # a file whose task takes this long is a straggler: kept out of the speed, remembered as a cost


def parse_mode(spec):
    """`tag:options[@NAME=V[,NAME=V...]]` -> (tag, options, [(name, value)]); ValueError when malformed. The environment
    part is exported to both compilers of that mode only (rg-run.sh), so values have no comma and no space."""
    head, _, env = spec.partition('@')
    match = re.fullmatch(r'([A-Za-z0-9_]+):([A-Za-z0-9_.=+/,-]*)', head)
    if not match:
        raise ValueError('mode %r: want tag:options (tag letters/digits, options without spaces or quotes)' % spec)
    pairs = []
    if '@' in spec:
        for item in env.split(','):
            found = re.fullmatch(r'([A-Za-z_][A-Za-z0-9_]*)=([A-Za-z0-9_.:/=+-]*)', item)
            if not found:
                raise ValueError('mode %r: environment wants NAME=VALUE[,NAME=VALUE] after @, got %r' % (spec, item))
            pairs.append(found.groups())
    return match.group(1), match.group(2), pairs


def leak_count(text):
    """Internal-name leaks (`#d<digit>`) in a .mac text; rg-run.sh's leak_n does the same with grep."""
    return len(re.findall(r'#d[0-9]', text))


def leak_found(parent_text, cur_text):
    return leak_count(cur_text) > leak_count(parent_text)


def parse_stat(line):
    """`STAT <file> <tag> <parent_lines> <cur_lines> <parent_rc> <cur_rc>` -> dict, or None for any other line."""
    parts = line.split()
    if len(parts) != 7 or parts[0] != 'STAT' or not all(p.lstrip('-').isdigit() for p in parts[3:]):
        return None
    return {'file': parts[1], 'tag': parts[2], 'pl': int(parts[3]), 'cl': int(parts[4]), 'prc': int(parts[5]),
            'crc': int(parts[6])}


def rc_class(rc):
    return '0' if rc == 0 else '1' if rc == 1 else 'other'


def summarize_stats(rows, diffs, tags):
    """Per-mode `STATS` lines from the parsed STAT rows and the DIFF lines: files, identical, the rc distribution of the
    current and the parent compiler, line totals of the raw .mac (files larger/smaller, net) and the 10 biggest changes."""
    changed = {tuple(d.split()[1:3]) for d in diffs}
    out = []
    for tag in tags:
        mine = [r for r in rows if r['tag'] == tag]
        if not mine:
            continue
        ident = sum(1 for r in mine if (r['file'], tag) not in changed)
        rcs = {}
        for who in ('crc', 'prc'):
            counts = {'0': 0, '1': 0, 'other': 0}
            for r in mine:
                counts[rc_class(r[who])] += 1
            rcs[who] = ' '.join('%s:%d' % kv for kv in counts.items())
        pl, cl = sum(r['pl'] for r in mine), sum(r['cl'] for r in mine)
        out.append('STATS %s: files %d identical %d | rc cur %s parent %s | lines parent %d cur %d net %+d, larger %d '
                   'smaller %d' % (tag, len(mine), ident, rcs['crc'], rcs['prc'], pl, cl, cl - pl,
                                   sum(1 for r in mine if r['cl'] > r['pl']), sum(1 for r in mine if r['cl'] < r['pl'])))
        for r in sorted((r for r in mine if r['cl'] != r['pl']), key=lambda r: (-abs(r['cl'] - r['pl']), r['file']))[:10]:
            out.append('STATS %s: top %+d %s (%d -> %d)' % (tag, r['cl'] - r['pl'], r['file'], r['pl'], r['cl']))
    return out


def selftest():
    bad = []

    def check(name, got, want):
        if got != want:
            bad.append('%s: got %r want %r' % (name, got, want))

    check('plain', parse_mode('plain:'), ('plain', '', []))
    check('opt', parse_mode('g:-g'), ('g', '-g', []))
    check('env', parse_mode('ver:@DCC_S3P4_VERIFY=1,DCC_S3P4_ABORT=1'),
          ('ver', '', [('DCC_S3P4_VERIFY', '1'), ('DCC_S3P4_ABORT', '1')]))
    check('optenv', parse_mode('g:-g@DCC_BIND_AUDIT=1'), ('g', '-g', [('DCC_BIND_AUDIT', '1')]))
    check('c', parse_mode('c:-c'), ('c', '-c', []))
    for badspec in ('x', 'x:-g@', 'x:@A', 'x:@A=1,', 'x:@1A=1', 'x:@A=a b', 'x:@A=$HOME', 'x:-g@A=1@B=2', ':-g', 'x:"-g"'):
        try:
            parse_mode(badspec)
            bad.append('accepted bad mode %r' % badspec)
        except ValueError:
            pass
    check('leak count', leak_count('ld hl,#d1\n#d23 x #d\n'), 2)
    check('leak none', leak_found('#d1\n', '#d1\n'), False)
    check('leak more', leak_found('#d1\n', '#d1 #d2\n'), True)
    check('leak new', leak_found('', 'x #d9'), True)
    check('leak fewer', leak_found('#d1 #d2', ''), False)
    check('bad stat', parse_stat('DIFF a plain mac'), None)
    rows = [parse_stat(l) for l in ('STAT a.c plain 10 12 0 0', 'STAT b.c plain 20 20 0 0', 'STAT c.c plain 5 3 1 0',
                                    'STAT a.c g 10 10 0 0')]
    got = summarize_stats(rows, ['DIFF a.c plain mac', 'DIFF c.c plain mac'], ['plain', 'g', 'none'])
    check('stats head', got[0], 'STATS plain: files 3 identical 1 | rc cur 0:3 1:0 other:0 parent 0:2 1:1 other:0 | '
                                'lines parent 35 cur 35 net +0, larger 1 smaller 1')
    check('stats top', got[1:3], ['STATS plain: top +2 a.c (10 -> 12)', 'STATS plain: top -2 c.c (5 -> 3)'])
    check('stats g', got[3], 'STATS g: files 1 identical 1 | rc cur 0:1 1:0 other:0 parent 0:1 1:0 other:0 | '
                             'lines parent 10 cur 10 net +0, larger 0 smaller 0')
    check('stats modes', len(got), 4)
    # the shell scanner (rg-run.sh --leak-test) on fixture files
    import tempfile
    with tempfile.TemporaryDirectory(dir=HERE) as tmp:
        files = {}
        for name, text in (('p0', '\tld hl,1\n'), ('p1', '\tld hl,#d3\n'), ('c1', '\tld hl,#d3\n\tld de,#d4\n'),
                           ('c0', '\tld hl,1\n')):
            files[name] = os.path.join(tmp, name + '.mac')
            with open(files[name], 'w') as handle:
                handle.write(text)
        for parent, cur, want in (('p0', 'c1', 'LEAK'), ('p1', 'c1', 'LEAK'), ('p1', 'p1', 'ok'), ('p1', 'c0', 'ok'),
                                  ('p0', 'c0', 'ok')):
            got = subprocess.run(['bash', RG_RUN, '--leak-test', files[parent], files[cur]], capture_output=True,
                                 text=True).stdout.strip()
            check('shell leak %s %s' % (parent, cur), got, want)
    for line in bad:
        print('SELFTEST FAIL', line)
    print('SELFTEST %s (%d failures)' % ('FAIL' if bad else 'PASS', len(bad)))
    return 1 if bad else 0


def corpus(repo, extras=(), no_tests=False):
    """Repo-relative paths of the tests corpus, then the absolute paths of every .c under each --extra directory."""
    files = []
    for directory in () if no_tests else GLOBS:
        path = os.path.join(repo, directory)
        files += [directory + '/' + n for n in os.listdir(path) if n.endswith('.c')]
    for extra in extras:
        for top, dirs, names in os.walk(extra):
            dirs.sort()
            files += [os.path.join(top, n) for n in sorted(names) if n.endswith('.c')]
    return files


def load_costs():
    try:
        with open(COSTS) as handle:
            return json.load(handle)
    except (OSError, ValueError):
        return {}


def assign(files, weights, jobs, repo, costs):
    """Weighted split of the file list. A remembered straggler (costs: tests/tcapblk.c -gline takes a minute whatever
    happens) sets the wall time by itself, so each goes first to the host that finishes it soonest (cost x jobs / weight
    = its time on one job) and occupies one job there; the other files (1 unit each, bigger sources first, so every
    host gets a mix of big and small programs) are then spread in proportion to the weight left on each host."""
    key = lambda f: (-costs.get(f, 1.0), -os.path.getsize(os.path.join(repo, f)), f)
    shares = [[] for _ in weights]
    busy = [0] * len(weights)    # jobs held by stragglers
    finish = [0.0] * len(weights)
    for f in sorted((f for f in files if f in costs), key=key):
        pick = min(range(len(weights)), key=lambda i: (max(finish[i], costs[f] * jobs[i] / weights[i]), -weights[i]))
        finish[pick] = max(finish[pick], costs[f] * jobs[pick] / weights[pick])
        busy[pick] += 1
        shares[pick].append(f)
    left = [w * max(0.05, 1 - min(b, j) / j) for w, b, j in zip(weights, busy, jobs)]
    load = [0.0] * len(weights)
    for f in sorted((f for f in files if f not in costs), key=key):
        pick = min(range(len(weights)), key=lambda i: ((load[i] + 1) / left[i], -left[i]))
        load[pick] += 1
        shares[pick].append(f)
    return shares


class RgHost(fz.Host):
    def __init__(self, conf, cur, parent, task, modes):
        super().__init__(conf, cur, task)
        self.parent_repo, self.modes = parent, modes
        self.remote_dir = 'dcc-sync-orch-rg-' + task
        if self.local:
            self.root, self.cur, self.parent = cur, cur, parent
            self.work = os.path.join(cur, 'build', 'rg-' + task)
            self.list = self.work + '.list'
        else:
            self.root = '$HOME/' + self.remote_dir
            self.cur, self.parent = self.root + '/cur', self.root + '/parent'
            self.work, self.list = self.root + '/work', self.root + '/rg.list'
        self.files = []
        self.result = None
        self.exports = ''   # 'export A=1; ' prefix for the driver, from --env
        self.extras = []    # absolute local directories of extra corpora (--extra), copied to remote hosts
        self.home = None    # remote $HOME, known after prepare()

    def remote_path(self, name):
        for index, extra in enumerate(self.extras):
            if name.startswith(extra + '/'):
                return '%s/%s/corpus/%d/%s' % (self.home, self.remote_dir, index, name[len(extra) + 1:])
        return name

    def unmap(self, text):
        if self.home:
            for index, extra in enumerate(self.extras):
                text = text.replace('%s/%s/corpus/%d/' % (self.home, self.remote_dir, index), extra + '/')
        return text

    def prepare(self):
        for repo in (self.repo, self.parent_repo):
            if not os.access(os.path.join(repo, 'dcc'), os.X_OK):
                raise RuntimeError('%s is not built (no ./dcc); build it first' % repo)
        if self.local:
            os.makedirs(os.path.dirname(self.list), exist_ok=True)
            with open(self.list, 'w') as handle:
                handle.write(''.join(f + '\n' for f in self.files))
            return
        self.sh('true', check=True)
        self.home = self.sh('echo $HOME', check=True).stdout.strip()
        text = ''.join(self.remote_path(f) + '\n' for f in self.files)
        corpus_dirs = ' '.join('%s/corpus/%d' % (self.root, i) for i in range(len(self.extras)))
        self.sh('rm -rf %s && mkdir -p %s %s %s' % (self.root, self.cur, self.parent, corpus_dirs), check=True)
        for index, extra in enumerate(self.extras):
            proc = subprocess.run(['rsync', '-a', '--include=*/', '--include=*.c', '--include=*.h', '--exclude=*',
                                   extra + '/', '%s:%s/corpus/%d/' % (self.target, self.remote_dir, index)],
                                  capture_output=True, text=True)
            if proc.returncode:
                raise RuntimeError('%s: sync of %s failed: %s' % (self.name, extra, proc.stderr[-300:]))
        for repo, target in ((self.repo, 'cur'), (self.parent_repo, 'parent')):
            sync = ('cd %s && git ls-files -z --cached --others --exclude-standard | '
                    'rsync -a --from0 --files-from=- . %s:%s/%s/' % (fz.shell_quote(repo), self.target,
                                                                     self.remote_dir, target))
            proc = subprocess.run(['bash', '-c', sync], capture_output=True, text=True)
            if proc.returncode:
                raise RuntimeError('%s: sync of %s failed: %s' % (self.name, repo, proc.stderr[-300:]))
        proc = subprocess.run(['rsync', '-a', RG_RUN, '%s:%s/rg-run.sh' % (self.target, self.remote_dir)],
                              capture_output=True, text=True)
        if proc.returncode:
            raise RuntimeError('%s: sync of rg-run.sh failed: %s' % (self.name, proc.stderr[-300:]))
        proc = subprocess.run(['ssh', '-o', 'BatchMode=yes', self.target, 'cat > %s' % self.list], input=text,
                              capture_output=True, text=True)
        if proc.returncode:
            raise RuntimeError('%s: could not write the file list: %s' % (self.name, proc.stderr[-300:]))
        for tree in (self.cur, self.parent):
            self.sh('export PATH=$HOME/GitHub/ntvcm:$PATH; cd %s && python3 scripts/build-dcc.py '
                    '--skip-debug-host --jobs %d >build-rg.log 2>&1 || { tail -n 15 build-rg.log; exit 1; }'
                    % (tree, self.jobs), check=True)

    def run_share(self):
        base = self.root + '/rg-' + self.task if not self.local else os.path.join(self.cur, 'build', 'rg-' + self.task)
        script = RG_RUN if self.local else self.root + '/rg-run.sh'
        args = ' '.join(fz.shell_quote(m) for m in self.modes)
        driver = 'bash %s %s %s %s %s %s %d %s >%s.log 2>&1' % (
            script, self.cur, self.parent + '/dcc', self.cur + '/dcc', self.work, self.list, self.jobs, args, base)
        # seconds are counted once the host's heavy lock is held, so queueing is not billed as slowness
        inner = ('unset DCC_RUNTIME; export PATH=$HOME/GitHub/ntvcm:$PATH; ' + self.exports
                 + 's=$(date +%%s); %s; rc=$?; '
                 'echo "$rc $(( $(date +%%s) - s ))" >%s.rc.tmp && mv %s.rc.tmp %s.rc' % (driver, base, base, base))
        launch = ('cd %s && rm -f %s.rc && nohup flock %s bash -c %s >/dev/null 2>&1 & echo started'
                  % (self.root, base, fz.LOCK, fz.shell_quote(inner)))
        self.sh(launch, check=True)
        failures = 0
        while True:
            time.sleep(5)
            try:
                proc = self.sh('cat %s.rc 2>/dev/null' % base, timeout=40)
            except (subprocess.TimeoutExpired, OSError):
                proc = None
            if proc is None or (proc.returncode and not proc.stdout.strip() and not self.local
                                and 'ssh' in proc.stderr.lower()):
                failures += 1
                if failures > 30:
                    raise RuntimeError('%s: lost contact while running the comparison (the remote job may still run)'
                                       % self.name)
                continue
            failures = 0
            if proc.stdout.strip():
                rc, secs = proc.stdout.split()
                break
        logdir = os.path.join(self.repo, 'build', 'rgsplit')
        os.makedirs(logdir, exist_ok=True)
        log = os.path.join(logdir, '%s-%s.log' % (self.task, self.name))
        text = self.unmap(self.sh('cat %s.log' % base).stdout)
        with open(log, 'w') as handle:
            handle.write(text)
        done = [l.split()[1] for l in text.splitlines() if l.startswith('done ')]
        times = {}
        for line in text.splitlines():
            parts = line.split()
            if len(parts) == 4 and parts[0] == 'TIME' and parts[1].isdigit():
                times.setdefault(parts[2], []).append(int(parts[1]) / 1000.0)
        self.result = {'rc': int(rc), 'secs': int(secs), 'log': log, 'text': text, 'done': done, 'times': times,
                       'diffs': [l for l in text.splitlines() if l.startswith('DIFF ')],
                       'leaks': [l for l in text.splitlines() if l.startswith('LEAK ')],
                       'stats': [r for r in map(parse_stat, text.splitlines()) if r]}

    def work_all(self):
        try:
            self.prepare()
            if self.files:
                self.run_share()
        except Exception as exc:  # reported in the summary; other hosts keep going
            self.error = str(exc)

    def cleanup(self):
        if self.local:
            self.sh('rm -rf %s %s %s.log %s.rc' % (self.work, self.list, self.work, self.work))
        else:
            self.sh('rm -rf %s' % self.root)


def main():
    if '--selftest' in sys.argv:
        return selftest()
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('cur')
    parser.add_argument('parent')
    parser.add_argument('task')
    parser.add_argument('--modes', default=DEFAULT_MODES, help='space list of tag:option (default: %(default)s)')
    parser.add_argument('--hosts', help='comma-separated subset of hosts.conf names (default: all)')
    parser.add_argument('--jobs', action='append', default=[], metavar='HOST=N', help='override jobs of a host')
    parser.add_argument('--dry-run', action='store_true', help='print the split and exit')
    parser.add_argument('--env', action='append', default=[], metavar='NAME=VALUE',
                        help='export NAME=VALUE to both compilers on every host (repeatable)')
    parser.add_argument('--no-probe', action='store_true',
                        help='use every selected host even if busy (its share then queues behind the running job)')
    parser.add_argument('--extra', action='append', default=[], metavar='DIR',
                        help='also compare every .c under DIR (repeatable; copied to the remote hosts with its .h '
                             'files, compiled with -I<its own directory>; reported with its local path)')
    parser.add_argument('--no-tests', action='store_true',
                        help='compare only the --extra directories, not the tests corpus')
    parser.add_argument('--leak-check', action='store_true',
                        help='print LEAK <file> <mode> when the current .mac has more `#d<digit>` internal-name '
                             'leaks than the parent\'s; any LEAK makes the run fail')
    parser.add_argument('--stats', action='store_true',
                        help='per mode: files, identical, rc distribution, .mac line totals and the 10 biggest changes')
    args = parser.parse_args()
    for pair in args.env:
        if not re.fullmatch(r'[A-Za-z_][A-Za-z0-9_]*=[A-Za-z0-9_.,:/=+-]*', pair):
            parser.error('--env wants NAME=VALUE with a plain value, got %r' % pair)
    if not re.fullmatch(r'[A-Za-z0-9_-]+', args.task):
        parser.error('task must be letters, digits, dash or underscore')
    modes = args.modes.split()
    if not modes:
        parser.error('--modes wants tag:option[@NAME=V,...] words')
    try:
        tags = [parse_mode(m)[0] for m in modes]
    except ValueError as exc:
        parser.error(str(exc))
    if len(set(tags)) != len(tags):
        parser.error('--modes: duplicate tag in %s' % tags)
    cur, parent = os.path.realpath(args.cur), os.path.realpath(args.parent)
    if cur == parent:
        parser.error('current and parent repo are the same directory')
    for repo in (cur, parent):
        if not os.path.isdir(os.path.join(repo, 'tests')):
            parser.error('%s is not a dcc repo' % repo)

    confs = fz.load_hosts(fz.CONF)
    if args.hosts:
        wanted = args.hosts.split(',')
        unknown = [w for w in wanted if w not in {c['name'] for c in confs}]
        if unknown:
            parser.error('unknown host(s) %s; known: %s' % (unknown, [c['name'] for c in confs]))
        confs = [c for c in confs if c['name'] in wanted]
    for override in args.jobs:
        name, _, number = override.partition('=')
        for conf in confs:
            if conf['name'] == name:
                conf['jobs'] = int(number)
    claims = {}
    if not args.no_probe:
        confs, claims = fz.acquire(confs, 'peek' if args.dry_run else 'wait')
    extras = [os.path.realpath(d) for d in args.extra]
    for directory in extras:
        if not os.path.isdir(directory):
            parser.error('--extra %s is not a directory' % directory)
    if args.no_tests and not extras:
        parser.error('--no-tests needs at least one --extra directory')
    learn = not extras and not args.no_tests   # only the tests corpus calibrates the host speeds and file costs
    hosts = [RgHost(c, cur, parent, args.task, modes) for c in confs]
    for host in hosts:
        host.exports = ''.join('export %s; ' % pair for pair in args.env)
        host.exports += 'export RG_LEAK=1; ' * args.leak_check + 'export RG_STATS=1; ' * args.stats
        host.extras = extras

    files = corpus(cur, extras, args.no_tests)
    weights, basis = fz.weights_for(WINDOW, confs, fz.load_stats())
    costs = {f: c for f, c in load_costs().items() if f in set(files)}
    for host, share in zip(hosts, assign(files, weights, [h.jobs for h in hosts], cur, costs)):
        host.files = share
    total = sum(weights)
    print('RG (%s weights, %d straggler files): %d files x %d modes; ' % (basis, len(costs), len(files), len(modes))
          + ' '.join(
        '%s %d files (w=%.1f, %.0f%%)' % (h.name, len(h.files), w, 100 * w / total) for h, w in zip(hosts, weights)),
        flush=True)
    if args.dry_run:
        return 0

    start = time.time()
    threads = [threading.Thread(target=h.work_all) for h in hosts if h.files]
    for thread in threads:
        thread.start()
    for thread in threads:
        thread.join()

    ok = True
    for host in hosts:
        res = host.result
        if host.error:
            ok = False
            print('HOST %s: %s' % (host.name, host.error))
        elif res and (res['rc'] or res['done'] != [m.partition(':')[0] for m in modes]):
            ok = False
            print('HOST %s: comparison failed rc=%d, modes done %s (log %s)' % (
                host.name, res['rc'], res['done'], res['log']))
            for text_line in res['text'].splitlines()[-8:]:
                print('    [%s] %s' % (host.name, text_line[:200]))
    diffs = sorted({d for h in hosts if h.result for d in h.result['diffs']})
    for line in diffs:
        print(line)
    leaks = sorted({l for h in hosts if h.result for l in h.result['leaks']}) if args.leak_check else []
    for line in leaks:
        print(line)
    if args.stats:
        rows = [r for h in hosts if h.result for r in h.result['stats']]
        for line in summarize_stats(rows, diffs, tags):
            print(line)
    for host in hosts:
        if host.result:
            print('    %s %d files %ds rc=%d' % (host.name, len(host.files), host.result['secs'], host.result['rc']))

    # refresh the measured per-core speed (file compiles per second per job, from the per-compile times, so a
    # straggler file or a host that waited for the others does not distort it) for hosts that ran a meaningful share
    stats = fz.load_stats()
    seen = {}
    for host in hosts:
        res = host.result
        runs = len(host.files) * len(modes)
        if not learn or not (res and res['rc'] == 0 and res['times']):
            continue
        slow = {f for f, t in res['times'].items() if max(t) >= SLOW_SECS}
        normal = [t for f, ts in res['times'].items() if f not in slow for t in ts]
        if not normal:
            continue
        mean = sum(normal) / len(normal)
        seen.update({f: round(max(t) / mean, 1) if f in slow else 1.0 for f, t in res['times'].items()})
        if runs >= fz.MIN_SEEDS and mean > 0:
            old = stats.setdefault(WINDOW, {}).get(host.name)
            stats[WINDOW][host.name] = 1 / mean if not old else fz.EMA * (1 / mean) + (1 - fz.EMA) * old
    os.makedirs(fz.HOME, exist_ok=True)
    with open(fz.STATS, 'w') as handle:
        json.dump(stats, handle, indent=1, sort_keys=True)
    if seen:
        known = load_costs()
        for f, cost in seen.items():
            if cost > 1.0:
                known[f] = cost
            else:
                known.pop(f, None)
        with open(COSTS, 'w') as handle:
            json.dump(known, handle, indent=1, sort_keys=True)
    got = [stats.get(WINDOW, {}).get(h.name) for h in hosts]
    if all(got):
        speed_total = sum(h.jobs * g for h, g in zip(hosts, got))
        print('speed %s: ' % WINDOW + ' | '.join(
            '%s %.3f compiles/s/job (x%.2f of %s), %.0f%% share' % (h.name, g, g / got[0], hosts[0].name,
                                                                   100 * h.jobs * g / speed_total)
            for h, g in zip(hosts, got)))

    if ok:
        for host in hosts:
            host.cleanup()
    shares = ' '.join('%s %.0f%%' % (h.name, 100 * len(h.files) / len(files)) for h in hosts if h.files)
    secs = time.time() - start
    if ok and not diffs and not leaks:
        print('RG PASS: %d files x %d modes identical (%s, %ds)' % (len(files), len(modes), shares, secs))
        return 0
    print('RG FAIL: %d difference(s)%s%s in %d files x %d modes (%s, %ds; logs %s/build/rgsplit)' % (
        len(diffs), ', %d leak(s)' % len(leaks) if leaks else '', '' if ok else ', host errors', len(files),
        len(modes), shares, secs, cur))
    return 1


if __name__ == '__main__':
    sys.exit(main())
