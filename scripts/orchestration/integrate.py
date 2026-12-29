#!/usr/bin/env python3
"""integrate.py [--wt ~/dcc-wt/integration] [--target <sha|branch>] [--push] [--skip-prepush] [--watch-ci]
              [--main-tree <repo's main working tree>] [--remote origin] [--branch main] [--build-cmd CMD] [--prepush-cmd CMD]
              [--gh gh] [--selftest]

The orchestrator's integration routine (replaces the hand-typed sequence). It never merges and never forces anything.
  1. `git -C <main-tree> fetch <remote>` (remote-tracking refs only; the main tree's working files are not touched).
     Reports the upstream commits (<remote>/<branch> ahead of local <branch>). REFUSES (exit 3, message says what to do) when
     local <branch> is strictly behind the remote (`origin ahead`: merge/fast-forward it by hand first) or diverged
     (`not a descendant of origin/main`: needs a manual merge), and when --target does not descend from <remote>/<branch>.
  2. Checks out the target (default: local <branch>) DETACHED in the integration worktree --wt (a worktree of the same
     repository; refused when it has uncommitted changes, `build/` ignored): `git -C <wt> checkout --detach <sha>`.
  3. Builds there (default `python3 scripts/build-dcc.py --skip-debug-host --jobs 4`, --build-cmd overrides; log
     <wt>/build/integrate-build.log), then runs `python3 scripts/prepush.py --keep-going --parallel 4` (--prepush-cmd
     overrides; log <wt>/build/integrate-prepush.log) unless --skip-prepush, and parses the result: ONLY the known environmental
     failure is accepted, namely the failed-step list being exactly `host-baselines` and the failing host app being only
     `tvastruc` (`FAIL  tvastruc` in the step output; seen in /tmp/prepush-*.log); it is printed. Anything else fails (exit 1).
  4. Without --push this is a dry run: `INTEGRATE READY <sha>` and what the push would do (the commits, the command).
     --push (not combinable with --skip-prepush: the verification must have run) pushes ONLY after everything passed:
     it re-fetches, requires local <branch> == the verified sha == the worktree HEAD, <remote>/<branch> an ancestor of that
     sha, then runs `git -C <main-tree> push <remote> <branch>` (fast-forward only, never --force) and prints
     `INTEGRATE PUSHED <sha>`. --watch-ci then finds the run of that sha (`gh run list --workflow ci.yml --branch <branch> --limit 10 --json
     databaseId,headSha,status,conclusion`, waits up to 3 min for it to appear) and runs `gh run watch <id> --exit-status`;
     a cancelled job (conclusion cancelled) is re-run ONCE with `gh run rerun <id> --failed` and watched again.
Exit: 0 READY/PUSHED (CI green with --watch-ci), 1 verification or CI failed, 2 usage, 3 refused (manual action needed).
--selftest runs unit tests and scenario tests with throwaway repositories (bare remote, clones, a fake gh).
Typical: integrate.py --skip-prepush            (quick check)       integrate.py --push --watch-ci   (the real thing)
"""
import argparse
import json
import os
import re
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
os.environ.pop('DCC_RUNTIME', None)  # test the runtime of the tree, not an installed one
HOME = os.environ.get('DCC_ORCH_HOME') or os.path.expanduser('~/dcc-plan')


def main_tree():
    """The repository's main working tree: DCC_MAIN_TREE, else the first `git worktree list` entry of this checkout."""
    if os.environ.get('DCC_MAIN_TREE'):
        return os.environ['DCC_MAIN_TREE']
    out = subprocess.run(['git', '-C', HERE, 'worktree', 'list', '--porcelain'], capture_output=True, text=True).stdout
    for line in out.splitlines():
        if line.startswith('worktree '):
            return line[len('worktree '):]
    return os.path.abspath(os.path.join(HERE, '..', '..'))


DEFAULT_WT = os.path.join(os.environ.get('DCC_ORCH_WT') or os.path.expanduser('~/dcc-wt'), 'integration')
DEFAULT_MAIN = main_tree()
BUILD_CMD = 'python3 scripts/build-dcc.py --skip-debug-host --jobs 4'
PREPUSH_CMD = 'python3 scripts/prepush.py --keep-going --parallel 4'
ACCEPTED_STEPS = ['host-baselines']
ACCEPTED_APPS = ['tvastruc']


class Refused(Exception):
    pass


class Failed(Exception):
    pass


# ---------------------------------------------------------------- pure functions
def parse_prepush(text, rc):
    """-> (verdict, detail). verdict 'pass' | 'accepted' (only the known host-baselines/tvastruc failure) | 'fail'."""
    failed = []
    for line in text.splitlines():
        match = re.match(r'^Failed: (.*)$', line)
        if match:
            failed = [x.strip() for x in match.group(1).split(',') if x.strip()]
    apps = sorted(set(re.findall(r'^\s+FAIL\s+(\S+)\s+[0-9.]+s\s*$', text, re.M)))
    if rc == 0 and not failed:
        return 'pass', 'all steps passed'
    if failed == ACCEPTED_STEPS and apps == ACCEPTED_APPS:
        return 'accepted', 'known environmental failure only: step host-baselines, app tvastruc (`FAIL  tvastruc`)'
    return 'fail', 'rc=%d, failed steps %s, failing apps %s' % (rc, failed or 'none listed', apps or 'none shown')


def classify_history(local, remote, is_ancestor):
    """Relation of local branch tip to the remote tip: 'same', 'ahead' (local has more: fine), 'behind' (origin ahead),
    'diverged'. is_ancestor(a, b) -> bool."""
    if local == remote:
        return 'same'
    if is_ancestor(remote, local):
        return 'ahead'
    if is_ancestor(local, remote):
        return 'behind'
    return 'diverged'


def pick_run(runs, sha):
    """Run entry (dict with databaseId, headSha, ...) of the newest run whose headSha is sha, or None."""
    for run in runs:
        if run.get('headSha') == sha:
            return run
    return None


def is_cancelled(view):
    """`gh run view --json conclusion,jobs` dict -> True when the run or any of its jobs was cancelled."""
    if view.get('conclusion') == 'cancelled':
        return True
    return any(job.get('conclusion') == 'cancelled' for job in view.get('jobs', []))


# ---------------------------------------------------------------- git helpers
def git(tree, *args, check=False):
    proc = subprocess.run(['git', '-C', tree] + list(args), capture_output=True, text=True)
    if check and proc.returncode:
        raise Failed('git %s failed: %s' % (' '.join(args[:3]), (proc.stderr or proc.stdout).strip()[-300:]))
    return proc


def rev(tree, ref):
    proc = git(tree, 'rev-parse', '--verify', '--quiet', ref + '^{commit}')
    return proc.stdout.strip() if proc.returncode == 0 else None


def ancestor(tree):
    return lambda a, b: git(tree, 'merge-base', '--is-ancestor', a, b).returncode == 0


def run_logged(command, cwd, log, timeout):
    """Run a shell command with output to `log`; returns (rc, text)."""
    os.makedirs(os.path.dirname(log), exist_ok=True)
    with open(log, 'w') as handle:
        try:
            rc = subprocess.run(['timeout', '-k', '10', str(timeout), 'bash', '-c', command], cwd=cwd, stdin=subprocess.DEVNULL,
                                stdout=handle, stderr=subprocess.STDOUT).returncode
        except KeyboardInterrupt:
            rc = 130
    with open(log, errors='replace') as handle:
        return rc, handle.read()


def worktree_clean(wt):
    status = git(wt, 'status', '--porcelain').stdout
    return [l for l in status.splitlines() if 'build/' not in l.split(' ', 2)[-1] and not l.startswith('?? build')]


def common_dir(tree):
    out = git(tree, 'rev-parse', '--path-format=absolute', '--git-common-dir').stdout.strip()
    return os.path.realpath(out) if out else None


# ---------------------------------------------------------------- the routine
def check_remote(args):
    """Fetch and compare. Returns (sha to integrate, remote tip, local tip). Raises Refused."""
    main = args.main_tree
    proc = git(main, 'fetch', args.remote)
    if proc.returncode:
        raise Failed('git fetch %s failed: %s' % (args.remote, proc.stderr.strip()[-300:]))
    remote_ref = '%s/%s' % (args.remote, args.branch)
    local, remote = rev(main, args.branch), rev(main, remote_ref)
    if not local or not remote:
        raise Failed('cannot resolve %s / %s in %s' % (args.branch, remote_ref, main))
    ahead = git(main, 'log', '--format=%h %s', '%s..%s' % (local, remote)).stdout.splitlines()
    print('UPSTREAM %s is %d commit(s) ahead of local %s%s' % (remote_ref, len(ahead), args.branch,
                                                                ':' if ahead else ''))
    for line in ahead[:10]:
        print('    ' + line[:110])
    relation = classify_history(local, remote, ancestor(main))
    if relation == 'behind':
        raise Refused('origin ahead: %s has %d commit(s) that local %s lacks and local %s is an ancestor of it. Bring '
                      '%s up to date by hand first (e.g. `git -C %s merge --ff-only %s`); this tool never merges.'
                      % (remote_ref, len(ahead), args.branch, args.branch, args.branch, main, remote_ref))
    if relation == 'diverged':
        raise Refused('local %s is not a descendant of %s (diverged: %d upstream commit(s) are not in it). Merge '
                      '%s into %s by hand (needs a manual merge); this tool never merges.' % (
                          args.branch, remote_ref, len(ahead), remote_ref, args.branch))
    sha = rev(main, args.target) if args.target else local
    if not sha:
        raise Failed('cannot resolve --target %s' % args.target)
    if not ancestor(main)(remote, sha):
        raise Refused('target %s does not descend from %s: not a descendant of origin/%s' % (sha[:10], remote_ref, args.branch))
    return sha, remote, local


def integrate(args):
    main, wt = os.path.realpath(args.main_tree), os.path.realpath(args.wt)
    args.main_tree = main
    if args.push and args.skip_prepush:
        raise Refused('--push needs the verification: refusing with --skip-prepush')
    if args.watch_ci and not args.push:
        raise Refused('--watch-ci follows a push: give --push as well')
    if not os.path.isdir(wt) or common_dir(wt) != common_dir(main):
        raise Failed('%s is not a worktree of %s' % (wt, main))
    sha, remote, local = check_remote(args)
    dirty = worktree_clean(wt)
    if dirty:
        raise Refused('%s has uncommitted changes (%d, e.g. %s); commit or clean it first' % (wt, len(dirty), dirty[0]))
    git(wt, 'checkout', '--detach', sha, check=True)
    print('CHECKOUT %s detached at %s' % (wt, sha[:10]))
    log_dir = os.path.join(wt, 'build')
    start = time.time()
    rc, text = run_logged(args.build_cmd, wt, os.path.join(log_dir, 'integrate-build.log'), 3600)
    print('BUILD rc=%d (%ds, %s/integrate-build.log)' % (rc, time.time() - start, log_dir))
    if rc:
        raise Failed('build failed:\n' + '\n'.join(text.splitlines()[-8:]))
    verified = 'build only (prepush skipped)'
    if not args.skip_prepush:
        start = time.time()
        rc, text = run_logged(args.prepush_cmd, wt, os.path.join(log_dir, 'integrate-prepush.log'), 5400)
        verdict, detail = parse_prepush(text, rc)
        print('PREPUSH %s: %s (%ds, %s/integrate-prepush.log)' % (verdict.upper(), detail, time.time() - start, log_dir))
        if verdict == 'fail':
            raise Failed('prepush failed')
        verified = 'prepush ' + verdict
    commits = git(main, 'log', '--format=%h %s', '%s..%s' % (remote, sha)).stdout.splitlines()
    if not args.push:
        print('INTEGRATE READY %s' % sha)
        print('  verified: %s. Push would send %d commit(s) to %s/%s with `git -C %s push %s %s` (fast-forward only):' % (
            verified, len(commits), args.remote, args.branch, main, args.remote, args.branch))
        for line in commits[:8]:
            print('    ' + line[:110])
        return 0
    # push: re-check everything at the last moment
    sha2, remote2, local2 = check_remote(args)
    head = rev(wt, 'HEAD')
    if not (sha2 == sha == head == local2):
        raise Refused('the verified sha %s is not what would be pushed (local %s %s, worktree HEAD %s, target %s); '
                      'fast-forward %s to the verified sha and run again' % (sha[:10], args.branch, local2[:10], head[:10],
                                                                           sha2[:10], args.branch))
    if not ancestor(main)(remote2, sha):
        raise Refused('%s/%s is not an ancestor of %s: refusing a non fast-forward push' % (args.remote, args.branch, sha[:10]))
    proc = git(main, 'push', args.remote, args.branch)
    print((proc.stdout + proc.stderr).strip()[-400:])
    if proc.returncode:
        raise Failed('git push failed rc=%d' % proc.returncode)
    print('INTEGRATE PUSHED %s' % sha)
    if args.watch_ci:
        return watch_ci(args, sha)
    return 0


def gh(args, *argv, timeout=900):
    return subprocess.run([args.gh] + list(argv), cwd=args.main_tree, capture_output=True, text=True, timeout=timeout)


def watch_ci(args, sha):
    run = None
    for _ in range(36):
        proc = gh(args, 'run', 'list', '--workflow', 'ci.yml', '--branch', args.branch, '--limit', '10', '--json',
                  'databaseId,headSha,status,conclusion', timeout=60)
        try:
            run = pick_run(json.loads(proc.stdout or '[]'), sha)
        except ValueError:
            run = None
        if run:
            break
        time.sleep(5)
    if not run:
        print('CI: no run for %s appeared within 3 minutes (check the Actions tab)' % sha[:10])
        return 1
    run_id = str(run['databaseId'])
    for attempt in (1, 2):
        print('CI: watching run %s (attempt %d)' % (run_id, attempt), flush=True)
        proc = gh(args, 'run', 'watch', run_id, '--exit-status')
        if proc.returncode == 0:
            print('CI PASS run %s for %s' % (run_id, sha[:10]))
            return 0
        view = json.loads(gh(args, 'run', 'view', run_id, '--json', 'conclusion,jobs', timeout=60).stdout or '{}')
        if attempt == 1 and is_cancelled(view):
            print('CI: a job was cancelled; re-running the failed/cancelled jobs once', flush=True)
            rerun = gh(args, 'run', 'rerun', run_id, '--failed', timeout=60)
            if rerun.returncode:
                print('CI: rerun failed: %s' % (rerun.stderr or rerun.stdout).strip()[-200:])
                return 1
            time.sleep(5)
            continue
        print('CI FAIL run %s (conclusion %s)' % (run_id, view.get('conclusion')))
        return 1
    return 1


# ---------------------------------------------------------------- selftest
def selftest():
    failures = []

    def check(name, got, want):
        if got != want:
            failures.append(name)
            print('FAIL %s: got %r want %r' % (name, got, want))

    known = 'Failed: host-baselines\n      FAIL  tvastruc         1.12s\n        WARNING: x\n'
    check('prepush accepted', parse_prepush(known, 1)[0], 'accepted')
    check('prepush pass', parse_prepush('all good\n', 0)[0], 'pass')
    check('prepush other step', parse_prepush('Failed: host-baselines, script-tests\n      FAIL  tvastruc  1.1s\n', 1)[0], 'fail')
    check('prepush other app', parse_prepush(known + '      FAIL  tother   0.5s\n', 1)[0], 'fail')
    check('prepush no list', parse_prepush('boom\n', 1)[0], 'fail')
    anc = lambda a, b: (a, b) in {('r', 'l'), ('l', 'r')} or a == b
    check('hist same', classify_history('x', 'x', anc), 'same')
    check('hist ahead', classify_history('l', 'r', lambda a, b: (a, b) == ('r', 'l')), 'ahead')
    check('hist behind', classify_history('l', 'r', lambda a, b: (a, b) == ('l', 'r')), 'behind')
    check('hist diverged', classify_history('l', 'r', lambda a, b: False), 'diverged')
    check('pick run', pick_run([{'headSha': 'a', 'databaseId': 1}, {'headSha': 'b', 'databaseId': 2}], 'b')['databaseId'], 2)
    check('pick none', pick_run([], 'b'), None)
    check('cancelled job', is_cancelled({'conclusion': 'failure', 'jobs': [{'conclusion': 'cancelled'}]}), True)
    check('not cancelled', is_cancelled({'conclusion': 'failure', 'jobs': [{'conclusion': 'failure'}]}), False)

    base = os.path.join(HOME, 'probe', 'selftest', 'int-selftest')
    base = os.path.realpath(base)
    subprocess.run(['rm', '-rf', base])
    os.makedirs(base)
    env = dict(os.environ, GIT_AUTHOR_NAME='t', GIT_AUTHOR_EMAIL='t@t', GIT_COMMITTER_NAME='t', GIT_COMMITTER_EMAIL='t@t')

    def sh(*argv, cwd=base):
        return subprocess.run(list(argv), cwd=cwd, env=env, capture_output=True, text=True, check=True).stdout.strip()

    def commit(tree, name):
        with open(os.path.join(tree, name), 'w') as handle:
            handle.write(name)
        sh('git', 'add', name, cwd=tree)
        sh('git', 'commit', '-qm', name, cwd=tree)
        return sh('git', 'rev-parse', 'HEAD', cwd=tree)

    sh('git', 'init', '-q', '--bare', '-b', 'main', 'origin.git')
    sh('git', 'clone', '-q', 'origin.git', 'main')
    main, other, wt = [os.path.join(base, n) for n in ('main', 'other', 'wt')]
    sh('git', 'checkout', '-q', '-b', 'main', cwd=main)
    commit(main, 'a')
    sh('git', 'push', '-q', 'origin', 'main', cwd=main)
    sh('git', 'clone', '-q', 'origin.git', 'other')
    sh('git', 'worktree', 'add', '-q', '--detach', wt, cwd=main)
    fake_gh = os.path.join(base, 'gh')
    with open(fake_gh, 'w') as handle:
        handle.write('#!/bin/sh\ncase "$2" in\n list) echo \'[{"databaseId":7,"headSha":"\'$(git rev-parse HEAD)\'","status":"completed"}]\';;\n'
                     ' watch) if [ -f "%s/ran" ]; then exit 0; fi; touch "%s/ran"; exit 1;;\n'
                     ' view) echo \'{"conclusion":"cancelled","jobs":[{"conclusion":"cancelled"}]}\';;\n rerun) touch "%s/rerun";;\nesac\n'
                     % (base, base, base))
    os.chmod(fake_gh, 0o755)

    def run(*extra):
        parser_args = argparse.Namespace(wt=wt, target=None, push=False, skip_prepush=False, watch_ci=False, main_tree=main,
                                         remote='origin', branch='main', build_cmd='true',
                                         prepush_cmd='echo prepush ok', gh=fake_gh)
        for item in extra:
            setattr(parser_args, item[0], item[1])
        try:
            return integrate(parser_args)
        except Refused as exc:
            return 'refused: ' + str(exc)
        except Failed as exc:
            return 'failed: ' + str(exc)

    mine = commit(main, 'b')
    import contextlib
    import io
    with contextlib.redirect_stdout(io.StringIO()):
        check('dry run', run(), 0)
        check('wt at sha', rev(wt, 'HEAD'), mine)
        check('push + skip refused', str(run(('push', True), ('skip_prepush', True))).startswith('refused'), True)
        check('watch without push', str(run(('watch_ci', True))).startswith('refused'), True)
        with open(os.path.join(wt, 'dirty.txt'), 'w') as handle:
            handle.write('x')
        check('dirty refused', 'uncommitted' in str(run()), True)
        os.remove(os.path.join(wt, 'dirty.txt'))
        check('build failure', str(run(('build_cmd', 'false'))).startswith('failed: build failed'), True)
        check('prepush failure', str(run(('prepush_cmd', 'echo Failed: other; exit 1'))).startswith('failed'), True)
        sh('git', 'push', '-q', 'origin', 'main', cwd=main)
        # upstream moves on: another clone pushes
        sh('git', 'pull', '-q', '--ff-only', cwd=other)
        commit(other, 'c')
        sh('git', 'push', '-q', 'origin', 'main', cwd=other)
        behind = run()
        check('origin ahead refused', str(behind).startswith('refused: origin ahead'), True)
        sh('git', 'reset', '-q', '--hard', 'origin/main', cwd=main)   # main now has c (fetched by the run above)
        mine2 = commit(main, 'd')
        commit(other, 'e')
        sh('git', 'push', '-q', 'origin', 'main', cwd=other)
        div = run()
        check('diverged refused', 'not a descendant' in str(div), True)
        sh('git', 'fetch', '-q', 'origin', cwd=main)
        sh('git', 'reset', '-q', '--hard', 'origin/main', cwd=main)
        mine3 = commit(main, 'f')
        check('push moves the remote', run(('push', True)), 0)
        check('remote has f', sh('git', '--git-dir=origin.git', 'rev-parse', 'main'), mine3)
        mine4 = commit(main, 'g')
        # the verified sha differs from what would be pushed: target older than main
        refused = run(('push', True), ('target', mine3))
        check('push refused when not the verified sha', str(refused).startswith('refused: the verified sha'), True)
        check('remote unchanged', sh('git', '--git-dir=origin.git', 'rev-parse', 'main'), mine3)
        check('push + ci watch with rerun', run(('push', True), ('watch_ci', True)), 0)
        check('rerun happened', os.path.exists(os.path.join(base, 'rerun')), True)
    subprocess.run(['git', '-C', main, 'worktree', 'remove', '--force', wt], capture_output=True)
    subprocess.run(['rm', '-rf', base])
    print('selftest: %s' % ('FAIL (%s)' % ', '.join(failures) if failures else 'ok'))
    return 1 if failures else 0


def main():
    if '--selftest' in sys.argv:
        return selftest()
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--wt', default=DEFAULT_WT)
    parser.add_argument('--target', help='sha or branch to integrate (default: local branch)')
    parser.add_argument('--push', action='store_true')
    parser.add_argument('--skip-prepush', action='store_true')
    parser.add_argument('--watch-ci', action='store_true')
    parser.add_argument('--main-tree', default=DEFAULT_MAIN)
    parser.add_argument('--remote', default='origin')
    parser.add_argument('--branch', default='main')
    parser.add_argument('--build-cmd', default=BUILD_CMD)
    parser.add_argument('--prepush-cmd', default=PREPUSH_CMD)
    parser.add_argument('--gh', default='gh')
    args = parser.parse_args()
    try:
        return integrate(args)
    except Refused as exc:
        print('INTEGRATE REFUSED: %s' % exc)
        return 3
    except Failed as exc:
        print('INTEGRATE FAIL: %s' % exc)
        return 1


if __name__ == '__main__':
    sys.exit(main())
