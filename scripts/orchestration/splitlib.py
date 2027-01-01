"""splitlib.py: the shared plugin layer of oraclesplit.py, sansplit.py, peepsplit.py and perfsplit.py (not a command).

The tools are thin plugins over the fuzzsplit.py host machinery (`fz`): they probe and claim the idle hosts of
hosts.conf (`local` is always one of them), split a file list over them weighted by jobs x speed (fz.weights_for,
fz.partition), rsync the repo trees and the --extra corpus directories to ~/dcc-sync-orch-<kind>-<task>/, build there,
run a worker script under /tmp/dcc-heavy.lock (nohup, polled over ssh so a dropped connection does not kill it), copy
the log back and remove the scratch directory when every host finished rc=0.
"""
import argparse
import importlib.util
import os
import re
import resource
import subprocess
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location('fuzzsplit', os.path.join(HERE, 'fuzzsplit.py'))
fz = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(fz)

shell_quote = fz.shell_quote
ENV_RE = r'[A-Za-z_][A-Za-z0-9_]*=[A-Za-z0-9_.,:/=+-]*'


def c_files(extras):
    """Absolute paths of every .c below each directory, sorted per directory."""
    files = []
    for extra in extras:
        for top, dirs, names in os.walk(extra):
            dirs.sort()
            files += [os.path.join(top, n) for n in sorted(names) if n.endswith('.c')]
    return files


def add_common_args(parser):
    parser.add_argument('--hosts', help='comma-separated subset of hosts.conf names (default: all idle hosts + local)')
    parser.add_argument('--jobs', action='append', default=[], metavar='HOST=N', help='override jobs of a host')
    parser.add_argument('--dry-run', action='store_true', help='print the split and exit')
    parser.add_argument('--no-probe', action='store_true',
                        help='use every selected host even if busy (its share then queues behind the running job)')
    parser.add_argument('--env', action='append', default=[], metavar='NAME=VALUE',
                        help='export NAME=VALUE to the compilers on every host (repeatable)')
    parser.add_argument('--extra', action='append', default=[], metavar='DIR',
                        help='corpus directory: every .c below it (repeatable; copied to remote hosts with its .h '
                             'files; reported with its local path)')


def check_common(parser, args):
    for pair in args.env:
        if not re.fullmatch(ENV_RE, pair):
            parser.error('--env wants NAME=VALUE with a plain value, got %r' % pair)
    if not re.fullmatch(r'[A-Za-z0-9_-]+', args.task):
        parser.error('task must be letters, digits, dash or underscore')
    extras = [os.path.realpath(d) for d in args.extra]
    for directory in extras:
        if not os.path.isdir(directory):
            parser.error('--extra %s is not a directory' % directory)
    return extras


def select_hosts(parser, args, usable=None):
    """hosts.conf -> --hosts subset -> --jobs overrides -> claim the idle ones (unless --no-probe) -> drop the hosts
    that `usable(conf)` rejects (it returns None or the reason; the reason is printed). Returns (confs, claims)."""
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
    if usable:
        good = []
        for conf in confs:
            why = usable(conf)
            if why:
                print('HOST %s excluded: %s' % (conf['name'], why), flush=True)
            else:
                good.append(conf)
        if not good:
            raise SystemExit('no usable host')
        confs = good
    return confs, claims


def ssh_check(conf, command):
    """Run `command` on the host (local: bash); returns the CompletedProcess."""
    argv = (['bash', '-c', command] if conf['target'] == 'local'
            else ['ssh', '-o', 'BatchMode=yes', '-o', 'ConnectTimeout=15', conf['target'], command])
    return subprocess.run(argv, capture_output=True, text=True, timeout=60)


class SplitHost(fz.Host):
    """One host of a split run. trees: name -> local repo path; every tree is rsynced (git-listed files, tracked and
    untracked) to <root>/<name> and built with build_cmd; local uses the trees in place (they must be built).
    scripts: local files rsynced to <root>/ (the worker). extras: --extra directories, rsynced to <root>/corpus/<i>/."""

    def __init__(self, conf, repo, task, kind, trees, scripts=(), extras=(), build_cmd=None, copy_local=False,
                 require_built=True):
        super().__init__(conf, repo, task)
        self.kind = kind
        self.remote_dir = 'dcc-sync-orch-%s-%s' % (kind, task)
        self.trees, self.scripts, self.extras = dict(trees), list(scripts), list(extras)
        self.build_cmd = build_cmd or ('unset DCC_RUNTIME; export PATH=$HOME/GitHub/ntvcm:$PATH; python3 scripts/build-dcc.py '
                                       '--skip-debug-host --jobs %d >build-split.log 2>&1 || '
                                       '{ tail -n 15 build-split.log; exit 1; }')
        self.files = []
        self.result = None
        self.home = None
        self.copied = copy_local or not self.local   # trees are copied to <root>/<name> and built there
        self.require_built = require_built
        if self.local:
            self.root = os.path.join(repo, 'build', '%s-%s' % (kind, task))
        else:
            self.root = '$HOME/' + self.remote_dir

    def tree(self, name):
        return '%s/%s' % (self.root, name) if self.copied else self.trees[name]

    def script(self, path):
        return path if self.local else '%s/%s' % (self.root, os.path.basename(path))

    def mounts(self):
        """(local directory, directory on this host) pairs: the corpus directories and the trees."""
        return ([(e, '%s/corpus/%d' % (self.root, i)) for i, e in enumerate(self.extras)]
                + [(r, self.tree(n)) for n, r in self.trees.items()])

    def hostpath(self, name):
        """Path of a local corpus/tree file on this host (absolute, $HOME expanded; call after prepare())."""
        if not self.local:
            for local_dir, there in self.mounts():
                if name.startswith(local_dir + '/'):
                    return (there + name[len(local_dir):]).replace('$HOME', self.home)
        return name

    def unmap(self, text):
        if self.home and not self.local:
            for local_dir, there in self.mounts():
                text = text.replace(there.replace('$HOME', self.home) + '/', local_dir + '/')
        return text

    def write_list(self, path, text):
        if self.local:
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, 'w') as handle:
                handle.write(text)
            return
        proc = subprocess.run(['ssh', '-o', 'BatchMode=yes', self.target, 'cat > %s' % path], input=text,
                              capture_output=True, text=True)
        if proc.returncode:
            raise RuntimeError('%s: could not write %s: %s' % (self.name, path, proc.stderr[-300:]))

    def prepare(self):
        if self.require_built:
            for repo in self.trees.values():
                problem = fz.build_problem(repo)
                if problem:
                    raise RuntimeError(problem)
        if not self.copied:
            os.makedirs(self.root, exist_ok=True)
            return
        if self.local:
            self.home = os.path.expanduser('~')
        else:
            self.sh('true', check=True)
            self.home = self.sh('echo $HOME', check=True).stdout.strip()
        # rsync destination prefix for this host: `host:dir` or a plain local directory
        dest = ('%s:%s' % (self.target, self.remote_dir)) if not self.local else self.root
        dirs = ' '.join([self.tree(n) for n in self.trees] + ([] if self.local else [
            '%s/corpus/%d' % (self.root, i) for i in range(len(self.extras))]))
        self.sh('rm -rf %s && mkdir -p %s' % (self.root, dirs), check=True)
        if not self.local:
            for index, extra in enumerate(self.extras):
                proc = subprocess.run(['rsync', '-a', '--include=*/', '--include=*.c', '--include=*.h', '--exclude=*',
                                       extra + '/', '%s/corpus/%d/' % (dest, index)], capture_output=True, text=True)
                if proc.returncode:
                    raise RuntimeError('%s: sync of %s failed: %s' % (self.name, extra, proc.stderr[-300:]))
        for name, repo in self.trees.items():
            sync = ('cd %s && git ls-files -z --cached --others --exclude-standard | '
                    'rsync -a --from0 --files-from=- . %s/%s/' % (shell_quote(repo), dest, name))
            proc = subprocess.run(['bash', '-c', sync], capture_output=True, text=True)
            if proc.returncode:
                raise RuntimeError('%s: sync of %s failed: %s' % (self.name, repo, proc.stderr[-300:]))
        if not self.local:
            for path in self.scripts:
                proc = subprocess.run(['rsync', '-a', path, '%s/%s' % (dest, os.path.basename(path))],
                                      capture_output=True, text=True)
                if proc.returncode:
                    raise RuntimeError('%s: sync of %s failed: %s' % (self.name, path, proc.stderr[-300:]))
        for name in self.trees:
            self.sh('cd %s && %s' % (self.tree(name), self.build_cmd % self.jobs if '%d' in self.build_cmd
                                     else self.build_cmd), check=True)

    def run_driver(self, driver, exports='', poll=5):
        """Run the shell command `driver` (its stdout/stderr go to the log) under the host's heavy lock; returns
        (rc, secs, log text). Seconds start once the lock is held, so queueing is not billed as slowness."""
        base = '%s/%s-%s' % (self.root, self.kind, self.task)
        inner = ('unset DCC_RUNTIME; export PATH=$HOME/GitHub/ntvcm:$PATH; ' + exports
                 + 's=$(date +%%s); %s >%s.log 2>&1; rc=$?; '
                 'echo "$rc $(( $(date +%%s) - s ))" >%s.rc.tmp && mv %s.rc.tmp %s.rc' % (driver, base, base, base, base))
        self.sh('mkdir -p %s' % self.root, check=True)
        launch = ('cd %s && rm -f %s.rc && nohup flock %s bash -c %s >/dev/null 2>&1 & echo started'
                  % (self.root, base, fz.LOCK, shell_quote(inner)))
        self.sh(launch, check=True)
        failures = 0
        while True:
            time.sleep(poll)
            try:
                proc = self.sh('cat %s.rc 2>/dev/null' % base, timeout=40)
            except (subprocess.TimeoutExpired, OSError):
                proc = None
            if proc is None or (proc.returncode and not proc.stdout.strip() and not self.local
                                and 'ssh' in proc.stderr.lower()):
                failures += 1
                if failures > 30:
                    raise RuntimeError('%s: lost contact while running (the remote job may still run)' % self.name)
                continue
            failures = 0
            if proc.stdout.strip():
                rc, secs = proc.stdout.split()
                break
        logdir = os.path.join(self.repo, 'build', self.kind + 'split')
        os.makedirs(logdir, exist_ok=True)
        text = self.unmap(self.sh('cat %s.log' % base).stdout)
        with open(os.path.join(logdir, '%s-%s.log' % (self.task, self.name)), 'w') as handle:
            handle.write(text)
        return int(rc), int(secs), text

    def cleanup(self):
        self.sh('rm -rf %s' % self.root)


def split_files(files, confs, window, repo_size_root=None):
    """Files sorted big first (every host gets a mix), partitioned by the smooth weighted round robin over
    jobs x speed. Returns (shares, weights, basis)."""
    weights, basis = fz.weights_for(window, confs, fz.load_stats())
    size = lambda f: os.path.getsize(f if os.path.isabs(f) else os.path.join(repo_size_root, f))
    ordered = sorted(files, key=lambda f: (-size(f), f))
    return fz.partition(ordered, weights), weights, basis


def split_by_cost(items, cost, weights, jobs):
    """Shares for items of very different cost, dearest first: each goes where it is expected to end first. One item runs
    on one core, so a host cannot end it before cost / speed of a core, however many cores it has."""
    shares, loads = [[] for _ in weights], [0.0] * len(weights)
    for item in sorted(items, key=lambda i: (-cost(i), i)):
        ends = [max((load + cost(item)) / weight, cost(item) * n / weight)
                for load, weight, n in zip(loads, weights, jobs)]
        best = ends.index(min(ends))
        shares[best].append(item)
        loads[best] += cost(item)
    return shares


def run_hosts(hosts, target):
    threads = [threading.Thread(target=target, args=(h,)) for h in hosts if h.files]
    for thread in threads:
        thread.start()
    for thread in threads:
        thread.join()


def work_done():
    """The last lines of a worker: the CPU seconds it used (not the elapsed time, which one slow file decides) and `done`."""
    used = resource.getrusage(resource.RUSAGE_CHILDREN)
    print('CPU\t%.3f' % max(used.ru_utime + used.ru_stime, 0.001))
    print('done')


def learn(window, hosts, cost=lambda item: 1):
    """Store the measured speed of the hosts (cost per CPU second), so that the next split lets them end together."""
    rates = {}
    for host in hosts:
        found = re.search(r'^CPU\t([0-9.]+)$', (host.result or {'text': ''})['text'], re.M)
        if found:
            rates[host.name] = sum(map(cost, host.files)) / float(found.group(1))
    fz.store_rates({window: rates})


def run_workers(hosts, command, limit, memory_gb=6):
    """Prepare every host that has files and run command(host) there, for at most `limit` seconds and with at most
    `memory_gb` of address space per process. Prints the failures. Returns True if every worker ended with rc 0 and a
    last line `done`; the output is in host.result['text']."""
    def work(host):
        try:
            host.prepare()
            rc, secs, text = host.run_driver('( ulimit -v %d; timeout -k 5 %d %s )' % (
                memory_gb << 20, limit, command(host)))
            host.result = {'rc': rc, 'secs': secs, 'text': text}
        except Exception as exc:
            host.error = str(exc)

    run_hosts(hosts, work)
    good = True
    for host in hosts:
        if host.error:
            good = False
            print('HOST %s: %s' % (host.name, host.error))
        elif host.result:
            lines = host.result['text'].splitlines()
            print('    %s %d files %ds rc=%d' % (host.name, len(host.files), host.result['secs'], host.result['rc']))
            if host.result['rc'] or lines[-1:] != ['done']:
                good = False
                print('HOST %s: worker failed (rc 124: over %d s)' % (host.name, limit))
                for line in lines[-6:]:
                    print('    [%s] %s' % (host.name, line[:200]))
    return good
