#!/usr/bin/env python3
"""fuzzsplit.py <repo> <task> WINDOW... [--hosts a,b] [--jobs host=N ...] [--dry-run] [--calibrate]

Runs the limited clang-oracle fuzz windows of fuzz.sh (BLK1 BLK2 FLT FRONT) on every host of hosts.conf at once.
The CENSUS window is not a fuzz window: it shards scripts/bind-stats.py (compile-only bind-stats census of the corpus
plus BLK1/BLK2) over the hosts with --shard I/N --shard-weights, collects each host's --raw JSON and merges them with
bind-stats.py --merge. Extra census arguments: --census-args '--fuzz FLT --configs default'.
Each window's seeds are split between the hosts in proportion to jobs x per-core speed, interleaved so every host sees
the whole range, so all hosts finish together. Speeds start from hosts.conf and are replaced by the throughput measured
on earlier runs (hosts.stats.json, one exponential average per window and host). Add a machine by adding a line to
hosts.conf; nothing else changes.

  local host  : runs in <repo> (must already be built: fuzz uses its ./dcc), under /tmp/dcc-heavy.lock
  remote host : the working tree is rsynced to ~/dcc-sync-orch-fz-<task> (tracked + untracked, no build output), built
                there, run under nohup (polled over ssh, so a dropped connection does not kill it), logs copied back
                to <repo>/build/fuzzsplit/, and the scratch dir removed when everything passed.
--calibrate benchmarks the hosts instead of splitting a real run: every host gets the SAME number of seeds per job
(3 each, drawn from the window), so the elapsed times compare directly; the measured per-job rates replace the stored
ones (windows default to BLK1 FLT). Run it when a host is added or its load changes.
--env NAME=VALUE (repeatable) exports a variable to the fuzz/census driver on EVERY host, remote ones included (the
caller's own environment is not forwarded to ssh), e.g. --env DCC_BIND_AUDIT=1. Values are limited to [A-Za-z0-9_.,:/=+-].
Coordination with other jobs: before splitting, every host is probed (claim file /tmp/dcc-claim-<host>.lock plus its
/tmp/dcc-heavy.lock). Busy hosts are left out and the windows are split over the free ones; if none is free it waits for
the first one (and 10 s for the others). The claims of the hosts used are held until the run ends, so gate-auto.py and a
second fuzzsplit.py steer away from them. --no-probe skips this (shares then queue behind the running job).
Never overlaps seeds between hosts and never runs more seeds than the windows hold. Exit 0 only if every run passed.
"""
import argparse
import concurrent.futures
import fcntl
import json
import os
import re
import subprocess
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
# Machine-local state (hosts.conf, learned speeds, reports, probes) lives outside the repository.
HOME = os.environ.get('DCC_ORCH_HOME') or os.path.expanduser('~/dcc-plan')
CONF = next((p for p in (os.path.join(HOME, 'hosts.conf'), os.path.join(HERE, 'hosts.conf.example'))
             if os.path.exists(p)), os.path.join(HOME, 'hosts.conf'))
STATS = os.path.join(HOME, 'hosts.stats.json')
LOCK = '/tmp/dcc-heavy.lock'
EMA = 0.5
MIN_SEEDS, MIN_SECS = 10, 5

# window name -> (seeds, extra driver arguments); identical to fuzz.sh
WINDOWS = {
    'BLK1': ('53964-54003,58652-58691,66436-66475,67047-67086,69961-70000',
             '--configs production --off known --timeout 6'),
    'BLK2': ('11460-11499,17444-17483,19000-19039,20200-20239,26400-26439',
             '--configs production --off known --timeout 6'),
    'FLT': ('9408-9447,11294-11333,14552-14591', '--gen float --configs production --timeout 6'),
    'FRONT': ('1-34', '--gen frontend --configs production'),
    'CENSUS': (None, ''),   # sharded scripts/bind-stats.py, see run_window
}


def load_hosts(path):
    hosts = []
    with open(path) as handle:
        for line in handle:
            fields = line.split('#', 1)[0].split()
            if len(fields) >= 3:
                hosts.append({'name': fields[0], 'target': fields[1], 'jobs': int(fields[2]),
                              'speed': float(fields[3]) if len(fields) > 3 else 1.0})
    return hosts


def expand(spec):
    seeds = []
    for part in spec.split(','):
        low, sep, high = part.partition('-')
        seeds.extend(range(int(low), int(high) + 1) if sep else [int(low)])
    return seeds


def compress(seeds):
    """Seed list -> the driver's range syntax ('a-b' needs b > a; a lone seed is just 'a')."""
    parts, i = [], 0
    seeds = sorted(seeds)
    while i < len(seeds):
        j = i
        while j + 1 < len(seeds) and seeds[j + 1] == seeds[j] + 1:
            j += 1
        parts.append(str(seeds[i]) if j == i else '%d-%d' % (seeds[i], seeds[j]))
        i = j + 1
    return ','.join(parts)


def partition(seeds, weights):
    """Smooth weighted round robin: deterministic, proportional, interleaved."""
    total = sum(weights)
    credit = [0.0] * len(weights)
    shares = [[] for _ in weights]
    for seed in seeds:
        for i, w in enumerate(weights):
            credit[i] += w
        pick = max(range(len(weights)), key=lambda i: credit[i])
        credit[pick] -= total
        shares[pick].append(seed)
    return shares


def build_problem(repo):
    """None, or why the local build of repo cannot be compared: remote hosts build the sources as they are now, so a local
    binary older than its sources would mix two versions in one result."""
    try:
        built = min(os.path.getmtime(os.path.join(repo, tool)) for tool in ('dcc', 'dccpeep', 'dccmake'))
    except OSError:
        return '%s is not built (no ./dcc, ./dccpeep or ./dccmake); build it first' % repo
    for folder, _, names in os.walk(os.path.join(repo, 'src')):
        for name in names:
            path = os.path.join(folder, name)
            if name.endswith(('.c', '.h', '.inc')) and os.path.getmtime(path) > built:
                return '%s is newer than the binaries of %s; build it again' % (os.path.relpath(path, repo), repo)
    return None


def load_stats():
    try:
        with open(STATS) as handle:
            return json.load(handle)
    except (OSError, ValueError):
        return {}


def store_rates(rates, replace=False):
    """Average the measured speeds {window: {host: rate}} into hosts.stats.json (replace: take them as they are); returns
    all speeds. Several runs may end together, so the file is read again under a lock."""
    os.makedirs(HOME, exist_ok=True)
    with open(STATS + '.lock', 'w') as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        stats = load_stats()
        for window, by_host in rates.items():
            known = stats.setdefault(window, {})
            for name, rate in by_host.items():
                known[name] = EMA * rate + (1 - EMA) * known[name] if known.get(name) and not replace else rate
        with open(STATS + '.new', 'w') as handle:
            json.dump(stats, handle, indent=1, sort_keys=True)
        os.replace(STATS + '.new', STATS)
    return stats


def weights_for(window, hosts, stats):
    def rates(name):
        got = [stats.get(name, {}).get(h['name']) for h in hosts]
        return got if all(got) else None

    own = rates(window)
    if own:
        return [h['jobs'] * m for h, m in zip(hosts, own)], 'measured'
    # no complete measurement for this window: reuse the host-to-host ratios of the windows that have one
    ratios = []
    for name in stats:
        got = rates(name)
        if got:
            ratios.append([m / got[0] for m in got])
    if ratios:
        mean = [sum(col) / len(col) for col in zip(*ratios)]
        return [h['jobs'] * r for h, r in zip(hosts, mean)], 'measured-other-window'
    return [h['jobs'] * h['speed'] for h in hosts], 'configured'


class Host:
    def __init__(self, conf, repo, task):
        self.name, self.target, self.jobs = conf['name'], conf['target'], conf['jobs']
        self.repo, self.task = repo, task
        self.local = self.target == 'local'
        self.remote_dir = 'dcc-sync-orch-fz-' + task
        self.root = repo if self.local else '$HOME/' + self.remote_dir
        self.census_args = '--fuzz BLK1 --fuzz BLK2'
        self.exports = ''   # 'export A=1; export B=2; ' prefix for the driver, from --env
        self.plan = []      # [(window, seed list | CENSUS shard dict)]
        self.results = {}   # window -> {'rc', 'secs', 'log'}
        self.error = None

    def sh(self, command, check=False, timeout=None):
        if self.local:
            argv = ['bash', '-c', command]
            cwd = self.repo
        else:
            argv = ['ssh', '-o', 'BatchMode=yes', '-o', 'ConnectTimeout=15', self.target, command]
            cwd = None
        proc = subprocess.run(argv, cwd=cwd, capture_output=True, text=True, timeout=timeout)
        if check and proc.returncode:
            raise RuntimeError('%s: %s failed rc=%d: %s' % (self.name, command[:80], proc.returncode,
                                                            (proc.stdout + proc.stderr)[-400:]))
        return proc

    def prepare(self):
        if self.local:
            problem = build_problem(self.repo)
            if problem:
                raise RuntimeError(problem)
            return
        self.sh('true', check=True)
        self.sh('rm -rf %s && mkdir -p %s' % (self.root, self.root), check=True)
        # --files-from does not recurse, so a submodule path (tests/extended-tests) is expanded to its files
        sync = ('cd %s && git ls-files -z --cached --others --exclude-standard | '
                'while IFS= read -r -d "" f; do '
                'if [ -d "$f" ] && [ ! -L "$f" ]; then find "$f" -type f ! -name .git -print0; '
                'else printf "%%s\\0" "$f"; fi; done | '
                'rsync -a --from0 --files-from=- . %s:%s/' % (self.repo, self.target, self.remote_dir))
        proc = subprocess.run(['bash', '-c', sync], capture_output=True, text=True)
        if proc.returncode:
            raise RuntimeError('%s: sync failed: %s' % (self.name, proc.stderr[-300:]))
        self.sh('unset DCC_RUNTIME; export PATH=$HOME/GitHub/ntvcm:$PATH; cd %s && python3 scripts/build-dcc.py '
                '--skip-debug-host --jobs %d >build-fz.log 2>&1' % (self.root, self.jobs), check=True)

    def run_window(self, window, share):
        census = isinstance(share, dict)
        base = 'build/fz-%s-%s' % (self.task, window)
        if census:
            weights = ','.join(str(w) for w in share['weights'])
            driver = ('python3 scripts/bind-stats.py --shard %d/%d --shard-weights %s --jobs %d --work-dir %s-work '
                      '--raw %s.json --no-keys-scan %s >%s.log 2>&1'
                      % (share['index'], share['count'], weights, self.jobs, base, base, self.census_args, base))
        else:
            spec, extra = WINDOWS[window]
            driver = ('python3 scripts/clang-oracle-fuzz.py --seeds %s %s --jobs %d --work %s >%s.log 2>&1'
                      % (compress(share), extra, self.jobs, base, base))
        # seconds are counted once the host's heavy lock is held, so queueing is not billed as slowness
        inner = ('unset DCC_RUNTIME; export PATH=$HOME/GitHub/ntvcm:$PATH; %ss=$(date +%%s); %s; rc=$?; '
                 'echo "$rc $(( $(date +%%s) - s ))" >%s.rc.tmp && mv %s.rc.tmp %s.rc'
                 % (self.exports, driver, base, base, base))
        launch = ('cd %s && rm -f %s.rc && nohup flock %s bash -c %s >/dev/null 2>&1 & echo started'
                  % (self.root, base, LOCK, shell_quote(inner)))
        self.sh(launch, check=True)
        failures = 0
        while True:
            time.sleep(10)
            try:
                proc = self.sh('cat %s/%s.rc 2>/dev/null' % (self.root, base), timeout=40)
                failures = 0
            except (subprocess.TimeoutExpired, OSError):
                proc = None
            if proc is None or (proc.returncode and not proc.stdout.strip() and self.target != 'local'
                                and 'ssh' in proc.stderr.lower()):
                failures += 1
                if failures > 30:
                    raise RuntimeError('%s: lost contact while running %s (the remote job may still run)'
                                       % (self.name, window))
                continue
            if proc.stdout.strip():
                rc, secs = proc.stdout.split()
                break
        logdir = os.path.join(self.repo, 'build', 'fuzzsplit')
        os.makedirs(logdir, exist_ok=True)
        log = os.path.join(logdir, '%s-%s-%s.log' % (self.task, self.name, window))
        text = self.sh('cat %s/%s.log' % (self.root, base)).stdout
        with open(log, 'w') as handle:
            handle.write(text)
        result = {'rc': int(rc), 'secs': int(secs), 'log': log, 'text': text, 'seeds': 0 if census else len(share)}
        if census:
            found = re.search(r'^compiles: (\d+)', text, re.M)
            result['seeds'] = int(found.group(1)) if found else 0
            if int(rc) == 0:
                raw = os.path.join(logdir, '%s-%s-CENSUS.json' % (self.task, self.name))
                with open(raw, 'w') as handle:
                    handle.write(self.sh('cat %s/%s.json' % (self.root, base)).stdout)
                result['raw'] = raw
        self.results[window] = result

    def work(self):
        try:
            self.prepare()
            for window, share in self.plan:
                if share:
                    self.run_window(window, share)
        except Exception as exc:  # reported in the summary; other hosts keep going
            self.error = str(exc)

    def cleanup(self):
        if not self.local:
            self.sh('rm -rf %s' % self.root)


def shell_quote(text):
    return "'" + text.replace("'", "'\\''") + "'"


CLAIM = '/tmp/dcc-claim-%s.lock'   # the file gate-auto.py holds for a whole gate, so gates and splits never share a host


def probe_host(conf):
    """('free', claim handle) when nobody claimed the host and its heavy lock is free; else ('busy'|'down', None)."""
    handle = open(CLAIM % conf['name'], 'w')
    try:
        fcntl.flock(handle, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except OSError:
        handle.close()
        return 'busy', None
    if conf['target'] == 'local':
        argv = ['flock', '-n', LOCK, 'true']
    else:
        argv = ['ssh', '-o', 'BatchMode=yes', '-o', 'ConnectTimeout=10', conf['target'], 'flock -n %s true' % LOCK]
    try:
        rc = subprocess.run(argv, capture_output=True, timeout=40).returncode
    except (subprocess.TimeoutExpired, OSError):
        rc = 255
    if rc == 0:
        return 'free', handle
    handle.close()
    return ('busy' if rc == 1 else 'down'), None


def acquire(confs, mode):
    """Claim the hosts that are free right now so a split never queues behind another job (the split would then
    finish late: its busy host starts its share last). mode 'wait': take the free ones at once; if none is free,
    wait for the first and give the others 10 s to follow. 'all': every host must be free (calibration).
    'peek': report only (dry run). Returns (confs to use, claim handles that must stay referenced until exit)."""
    held, down, first, grace = {}, set(), True, None
    while True:
        todo = [c for c in confs if c['name'] not in held and c['name'] not in down]
        with concurrent.futures.ThreadPoolExecutor(len(todo) or 1) as pool:
            results = list(pool.map(probe_host, todo))
        for conf, (state, handle) in zip(todo, results):
            if state == 'free':
                held[conf['name']] = handle
            elif state == 'down':
                down.add(conf['name'])
                print('fuzzsplit: HOST %s is unreachable (ssh): skipped. Tell the user.' % conf['name'], flush=True)
        busy = [c['name'] for c in confs if c['name'] not in held and c['name'] not in down]
        if not busy:
            break
        if mode == 'all':
            sys.exit('fuzzsplit: calibration needs idle hosts, but %s %s busy or unreachable'
                     % (', '.join(busy + sorted(down)), 'is' if len(busy + sorted(down)) == 1 else 'are'))
        if mode == 'peek':
            print('fuzzsplit: busy now (a real run would skip them): %s' % ', '.join(busy), flush=True)
            if not held:
                return confs, {}
            break
        if held:
            if first:
                print('fuzzsplit: %s busy; splitting over %s' % (', '.join(busy), ', '.join(held)), flush=True)
                break
            if grace is None:
                grace = time.time() + 10
            elif time.time() >= grace:
                print('fuzzsplit: %s still busy; splitting over %s' % (', '.join(busy), ', '.join(held)), flush=True)
                break
        elif first:
            print('fuzzsplit: every host is busy (%s); waiting for the first to free up' % ', '.join(busy), flush=True)
        first = False
        time.sleep(3)
    if not held:
        sys.exit('fuzzsplit: no host is reachable')
    return [c for c in confs if c['name'] in held], held


def tally(results):
    """Merge the driver's 'N programs: label n, ...' lines of every host, per line prefix."""
    merged = {}
    for res in results:
        for line in res['text'].splitlines():
            match = re.match(r'^(.*?)(\d+) programs: (.*)$', line)
            if not match:
                continue
            counts = merged.setdefault(match.group(1).strip(), {'programs': 0})
            counts['programs'] += int(match.group(2))
            for item in match.group(3).split(', '):
                label, _, number = item.rpartition(' ')
                if number.isdigit():
                    counts[label] = counts.get(label, 0) + int(number)
    return merged


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('repo')
    parser.add_argument('task')
    parser.add_argument('windows', nargs='*', choices=sorted(WINDOWS))
    parser.add_argument('--hosts', help='comma-separated subset of hosts.conf names (default: all)')
    parser.add_argument('--jobs', action='append', default=[], metavar='HOST=N', help='override jobs of a host')
    parser.add_argument('--dry-run', action='store_true', help='print the split and exit')
    parser.add_argument('--calibrate', action='store_true',
                        help='equal seeds per job on every host; store the measured speeds')
    parser.add_argument('--census-args', default='--fuzz BLK1 --fuzz BLK2',
                        help='arguments for scripts/bind-stats.py in the CENSUS window (default: %(default)s)')
    parser.add_argument('--env', action='append', default=[], metavar='NAME=VALUE',
                        help='export NAME=VALUE to the driver on every host (repeatable)')
    parser.add_argument('--no-probe', action='store_true',
                        help='use every selected host even if busy (its share then queues behind the running job)')
    args = parser.parse_args()
    for pair in args.env:
        if not re.fullmatch(r'[A-Za-z_][A-Za-z0-9_]*=[A-Za-z0-9_.,:/=+-]*', pair):
            parser.error('--env wants NAME=VALUE with a plain value, got %r' % pair)
    if args.calibrate and 'CENSUS' in args.windows:
        parser.error('CENSUS cannot be calibrated; its speed is measured by real runs')
    if not args.windows:
        if not args.calibrate:
            parser.error('give at least one window')
        args.windows = ['BLK1', 'FLT']

    if not re.fullmatch(r'[A-Za-z0-9_-]+', args.task):
        parser.error('task must be letters, digits, dash or underscore')
    repo = os.path.realpath(args.repo)
    confs = load_hosts(CONF)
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
        confs, claims = acquire(confs, 'all' if args.calibrate else 'peek' if args.dry_run else 'wait')
    hosts = [Host(c, repo, args.task) for c in confs]
    for host in hosts:
        host.census_args = args.census_args
        host.exports = ''.join('export %s; ' % pair for pair in args.env)
    stats = load_stats()

    for window in args.windows:
        if window == 'CENSUS':
            weights, basis = weights_for(window, confs, stats)
            total = sum(weights)
            permille = [max(1, round(1000 * w / total)) for w in weights]
            line = ['CENSUS (%s weights):' % basis]
            for i, (host, weight, share) in enumerate(zip(hosts, weights, permille)):
                host.plan.append((window, {'index': i, 'count': len(hosts), 'weights': permille}))
                line.append('%s shard %d/%d (w=%.1f, %.0f%%)' % (host.name, i, len(hosts), weight, share / 10.0))
            print(' '.join(line), flush=True)
            continue
        seeds = expand(WINDOWS[window][0])
        if args.calibrate:
            weights, basis = [float(c['jobs']) for c in confs], 'calibration, equal seeds per job'
            seeds = seeds[:3 * sum(c['jobs'] for c in confs)]
        else:
            weights, basis = weights_for(window, confs, stats)
        shares = partition(seeds, weights)
        line = ['%s (%s weights):' % (window, basis)]
        for host, share, weight in zip(hosts, shares, weights):
            host.plan.append((window, share))
            line.append('%s %d seeds (w=%.1f)' % (host.name, len(share), weight))
        print(' '.join(line), flush=True)
    if args.dry_run:
        return 0

    start = time.time()
    threads = [threading.Thread(target=h.work) for h in hosts if any(s for _, s in h.plan)]
    for thread in threads:
        thread.start()
    for thread in threads:
        thread.join()

    ok = True
    for host in hosts:
        if host.error:
            ok = False
            print('HOST %s: %s' % (host.name, host.error))
    for window in args.windows:
        runs = [(h, h.results[window]) for h in hosts if window in h.results]
        unit = 'compiles' if window == 'CENSUS' else 'seeds'
        merged = tally([r for _, r in runs])
        for prefix, counts in sorted(merged.items()):
            body = ', '.join('%s %d' % (k, v) for k, v in sorted(counts.items()) if k != 'programs')
            print('%s %s%d programs: %s' % (window, prefix + ' ' if prefix else '', counts['programs'], body))
        print('    ' + ' | '.join('%s %d %s %ds rc=%d' % (h.name, r['seeds'], unit, r['secs'], r['rc'])
                                  for h, r in runs))
        for h, r in runs:
            if r['rc']:
                ok = False
                for text_line in r['text'].splitlines():
                    if text_line.startswith('seed ') or ' programs: ' in text_line or text_line.startswith('  '):
                        print('    [%s] %s' % (h.name, text_line[:200]))
        if window == 'CENSUS':
            raws = [r['raw'] for _, r in runs if r.get('raw')]
            planned = [h for h in hosts if any(w == 'CENSUS' and s for w, s in h.plan)]
            if len(raws) != len(planned):
                ok = False
                print('CENSUS: not merged, only %d of %d shards produced results' % (len(raws), len(planned)))
            else:
                proc = subprocess.run([sys.executable, os.path.join(repo, 'scripts', 'bind-stats.py'), '--merge'] + raws,
                                      cwd=repo, capture_output=True, text=True)
                report = os.path.join(repo, 'build', 'fuzzsplit', '%s-CENSUS-merged.txt' % args.task)
                with open(report, 'w') as handle:
                    handle.write(proc.stdout + proc.stderr)
                if proc.returncode:
                    ok = False
                    print('CENSUS merge failed rc=%d: %s' % (proc.returncode, (proc.stdout + proc.stderr)[-300:]))
                else:
                    keep = [l for l in proc.stdout.splitlines()
                            if l.startswith(('never hit', 'compiles:', 'wrote ', '  FAIL'))]
                    print('CENSUS merged: ' + ' | '.join(keep[:8]) + ' (full table: %s)' % report)
    # refresh the measured per-core speed (seeds per second per job) for hosts that ran a meaningful share
    rates = {}
    for window in args.windows:
        for host in hosts:
            res = host.results.get(window)
            if res and res['rc'] == 0 and res['seeds'] >= MIN_SEEDS and res['secs'] >= MIN_SECS:
                rates.setdefault(window, {})[host.name] = res['seeds'] / (res['secs'] * host.jobs)
    stats = store_rates(rates, args.calibrate)
    for window in args.windows:
        got = [stats.get(window, {}).get(h.name) for h in hosts]
        if all(got):
            total = sum(h.jobs * g for h, g in zip(hosts, got))
            print('speed %s: ' % window + ' | '.join(
                '%s %.3f seeds/s/job (x%.2f of %s), %.1f seeds/s, %.0f%% share' % (
                    h.name, g, g / got[0], hosts[0].name, h.jobs * g, 100 * h.jobs * g / total)
                for h, g in zip(hosts, got)))
    if ok:
        for host in hosts:
            host.cleanup()
    print('fuzzsplit %s: %s in %ds (logs: %s/build/fuzzsplit)' % (
        args.task, 'PASS' if ok else 'FAIL', time.time() - start, repo))
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
