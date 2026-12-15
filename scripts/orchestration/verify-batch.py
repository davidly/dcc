#!/usr/bin/env python3
"""verify-batch.py: the orchestrator's acceptance check for a finished batch branch, and the landing step.

  verify-batch.py check <worktree> [--base main] [--deadcode] [--limit 103]
  verify-batch.py land  <worktree> --verdict clean|non-blocking [--base main] [--rm WORKTREE ...] [--limit 103]

check prints PASS/FAIL/WARN per item, then `VERIFY OK` (exit 0) or `VERIFY FAIL: <items>` (exit 1):
  clean     the worktree has no uncommitted changes
  descends  <base> is an ancestor of HEAD, so `git merge --ff-only` works
  gate      build/gate/history.txt has `<HEAD sha> full PASS clean` (a later line for the same sha is shown)
  perf      tests/perf_baselines.csv (base...HEAD) has no removed or changed row; appended rows are listed
  files     no .vscode/ or .github/copilot/ path in the diff, `git diff --check` clean; WARN when a BUG-nnn subject
            adds no tests/*.c
  deadcode  (with --deadcode) bin/deadcode.sh entry count <= --limit
  strays    WARN while a process still runs from or on the worktree
land runs check with the dead-code step forced, refuses unless it is OK, the main tree is on <base> and only the two
allowed local paths differ there; then `git merge --ff-only <branch>` in the main tree, removes the worktree, every
--rm worktree and the branch. --verdict records that the hunt review was CLEAN or NON-BLOCKING ONLY; it has no
default, so a batch is never landed by accident. Pushing, the integration build and prepush stay separate steps.
"""
import argparse
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))


def main_tree():
    """The repository's main working tree: DCC_MAIN_TREE, else the first `git worktree list` entry of this checkout."""
    if os.environ.get('DCC_MAIN_TREE'):
        return os.environ['DCC_MAIN_TREE']
    out = subprocess.run(['git', '-C', HERE, 'worktree', 'list', '--porcelain'], capture_output=True, text=True).stdout
    for line in out.splitlines():
        if line.startswith('worktree '):
            return line[len('worktree '):]
    return os.path.abspath(os.path.join(HERE, '..', '..'))


MAIN_TREE = main_tree()
ALLOWED_MAIN_STATUS = {' M .vscode/settings.json', '?? .github/copilot/'}
FORBIDDEN = ('.vscode/', '.github/copilot/')


def git(repo, *args):
    proc = subprocess.run(['git', '-C', repo, *args], capture_output=True, text=True)
    return proc.returncode, proc.stdout, proc.stderr


class Report:
    def __init__(self):
        self.failed = []

    def item(self, name, status, detail=''):
        print('%-5s %-9s %s' % (status, name, detail))
        if status == 'FAIL':
            self.failed.append(name)


def check_gate(rep, wt, sha):
    path = os.path.join(wt, 'build', 'gate', 'history.txt')
    lines = []
    if os.path.exists(path):
        for line in open(path):
            fields = line.split()
            if len(fields) >= 4 and len(fields[0]) >= 7 and sha.startswith(fields[0]):
                lines.append(line.strip())
    good = [l for l in lines if l.split()[1:4] == ['full', 'PASS', 'clean']]
    if not good:
        rep.item('gate', 'FAIL', 'no `full PASS clean` line for %s (%d other line(s) for the sha)' % (sha[:8], len(lines)))
        return
    later = [l for l in lines[lines.index(good[-1]) + 1:] if l.split()[2] != 'PASS' or l.split()[3] != 'clean']
    rep.item('gate', 'WARN' if later else 'PASS', good[-1] + ('  | later: ' + later[-1] if later else ''))


def check_perf(rep, wt, base):
    rc, out, _ = git(wt, 'diff', '-U0', '%s...HEAD' % base, '--', 'tests/perf_baselines.csv')
    removed = [l for l in out.splitlines() if l.startswith('-') and not l.startswith('---')]
    added = [l for l in out.splitlines() if l.startswith('+') and not l.startswith('+++')]
    if removed:
        rep.item('perf', 'FAIL', '%d removed/changed row(s): %s' % (len(removed), removed[0]))
    else:
        rep.item('perf', 'PASS', '%d appended row(s)%s' % (len(added), ': ' + ' '.join(l[1:].split(',')[0] for l in added) if added else ''))


def check_files(rep, wt, base):
    _, names, _ = git(wt, 'diff', '--name-only', '%s...HEAD' % base)
    bad = [n for n in names.split() if n.startswith(FORBIDDEN)]
    rc, _, _ = git(wt, 'diff', '--check', '%s...HEAD' % base)
    if bad:
        rep.item('files', 'FAIL', 'forbidden path(s) in the diff: ' + ' '.join(bad))
        return
    if rc:
        rep.item('files', 'FAIL', '`git diff --check` reports whitespace errors')
        return
    _, subjects, _ = git(wt, 'log', '--format=%s', '%s..HEAD' % base)
    _, added, _ = git(wt, 'diff', '--name-only', '--diff-filter=A', '%s...HEAD' % base)
    new_tests = [n for n in added.split() if n.startswith('tests/') and n.endswith('.c')]
    if re.search(r'BUG-\d+', subjects) and not new_tests:
        rep.item('files', 'WARN', 'a BUG-nnn subject but no new tests/*.c')
    else:
        rep.item('files', 'PASS', '%d file(s) changed, %d new test(s)' % (len(names.split()), len(new_tests)))


def check_deadcode(rep, wt, sha, limit):
    out = '/tmp/dead-verify-%s.txt' % sha[:8]
    proc = subprocess.run([os.path.join(HERE, 'deadcode.sh'), wt, out], capture_output=True, text=True, timeout=900)
    match = re.search(r'deadcode: (\d+) entries', proc.stdout + proc.stderr)
    if proc.returncode or not match:
        rep.item('deadcode', 'FAIL', 'deadcode.sh failed (rc %d): %s' % (proc.returncode, (proc.stdout + proc.stderr)[-200:]))
        return
    count = int(match.group(1))
    rep.item('deadcode', 'PASS' if count <= limit else 'FAIL', '%d entries (limit %d), list %s' % (count, limit, out))


def check_strays(rep, wt):
    ps = subprocess.run(['ps', '-eo', 'pid,etimes,args'], capture_output=True, text=True).stdout.splitlines()[1:]
    mine = {os.getpid(), os.getppid()}
    hits = []
    for line in ps:
        fields = line.split(None, 2)
        if len(fields) == 3 and int(fields[0]) not in mine and wt in fields[2] and 'verify-batch' not in fields[2]:
            hits.append('%s (%ss) %s' % (fields[0], fields[1], fields[2][:90]))
    rep.item('strays', 'WARN' if hits else 'PASS', '%d process(es) use the worktree%s' % (len(hits), ': ' + hits[0] if hits else ''))


def check(wt, base, want_deadcode, limit):
    rep = Report()
    rc, sha, err = git(wt, 'rev-parse', 'HEAD')
    if rc:
        print('FAIL  %s is not a git worktree: %s' % (wt, err.strip()))
        return rep, None
    sha = sha.strip()
    _, subjects, _ = git(wt, 'log', '--format=%h %s', '%s..HEAD' % base)
    print('HEAD %s, %d commit(s) on %s:' % (sha[:8], len(subjects.splitlines()), base))
    for line in subjects.splitlines():
        print('      ' + line)
    _, status, _ = git(wt, 'status', '--porcelain')
    dirty = [l for l in status.splitlines() if not l.startswith('?? build') and 'build/' not in l.split(' ', 2)[-1]]
    rep.item('clean', 'FAIL' if dirty else 'PASS', '%d uncommitted path(s)%s' % (len(dirty), ': ' + dirty[0] if dirty else ''))
    rc, _, _ = git(wt, 'merge-base', '--is-ancestor', base, 'HEAD')
    rep.item('descends', 'PASS' if rc == 0 else 'FAIL', 'main is an ancestor of HEAD' if rc == 0 else
             '%s is not an ancestor of HEAD: rebase first' % base)
    check_gate(rep, wt, sha)
    check_perf(rep, wt, base)
    check_files(rep, wt, base)
    if want_deadcode:
        check_deadcode(rep, wt, sha, limit)
    check_strays(rep, wt)
    print('VERIFY OK' if not rep.failed else 'VERIFY FAIL: ' + ', '.join(rep.failed))
    return rep, sha


def land(args):
    wt = os.path.realpath(args.worktree)
    rep, sha = check(wt, args.base, True, args.limit)
    if rep.failed or sha is None:
        return 1
    rc, branch, _ = git(wt, 'rev-parse', '--abbrev-ref', 'HEAD')
    branch = branch.strip()
    if rc or branch == 'HEAD':
        print('LAND REFUSED: the worktree is on a detached HEAD, there is no branch to merge')
        return 1
    _, current, _ = git(MAIN_TREE, 'rev-parse', '--abbrev-ref', 'HEAD')
    _, status, _ = git(MAIN_TREE, 'status', '--porcelain')
    extra = [l for l in status.splitlines() if l not in ALLOWED_MAIN_STATUS]
    if current.strip() != args.base or extra:
        print('LAND REFUSED: main tree is on %s with unexpected changes %s' % (current.strip(), extra[:3]))
        return 1
    rc, out, err = git(MAIN_TREE, 'merge', '--ff-only', branch)
    if rc:
        print('LAND FAILED: ' + (out + err).strip()[-300:])
        return 1
    for tree in [wt] + [os.path.realpath(p) for p in args.rm]:
        rc, out, err = git(MAIN_TREE, 'worktree', 'remove', '--force', tree)
        print('removed worktree %s%s' % (tree, '' if rc == 0 else ' FAILED: ' + err.strip()))
    rc, out, err = git(MAIN_TREE, 'branch', '-d', branch)
    print('deleted branch %s%s' % (branch, '' if rc == 0 else ' FAILED: ' + err.strip()))
    _, head, _ = git(MAIN_TREE, 'log', '--oneline', '-1')
    print('LANDED %s (verdict: %s); main = %s' % (branch, args.verdict, head.strip()))
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest='cmd', required=True)
    for name in ('check', 'land'):
        sp = sub.add_parser(name)
        sp.add_argument('worktree')
        sp.add_argument('--base', default='main')
        sp.add_argument('--limit', type=int, default=103)
        if name == 'check':
            sp.add_argument('--deadcode', action='store_true')
        else:
            sp.add_argument('--verdict', required=True, choices=['clean', 'non-blocking'])
            sp.add_argument('--rm', action='append', default=[], help='extra worktree to remove (repeatable)')
    args = parser.parse_args()
    if args.cmd == 'land':
        return land(args)
    rep, sha = check(os.path.realpath(args.worktree), args.base, args.deadcode, args.limit)
    return 1 if rep.failed or sha is None else 0


if __name__ == '__main__':
    sys.exit(main())
