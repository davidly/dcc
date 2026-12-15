#!/usr/bin/env python3
"""ddmin.py <input.c> --pred 'CMD with {}' [--out reduced.c] [--jobs 4] [--valid-cmd 'CMD with {}'] [--simplify] [--keep-tmp]
          [--selftest]

Delta-debugging reducer for compiler-bug reproducers. --pred is a shell command that exits 0 when the candidate file {} still
shows the bug (e.g. 'bash chk.sh {}' with clang and dcc disagreeing, or 'grep -q needle {}'); `{}` is replaced by the quoted
path of the candidate (always named cand.c) inside a private scratch directory that is also the command's working directory
(one per parallel slot, emptied after every run; the directory of the input is exported as DDMIN_DIR so a command can add
-I "$DDMIN_DIR"). --valid-cmd is a second command with the same convention that a candidate must ALSO pass (exit 0) before the
predicate is asked, e.g. 'clang -fsyntax-only -std=gnu99 -Werror -Wno-everything {}' or a -Werror compile, so the reduction stays
well-defined C (the original must pass both, else exit 2). Every command runs as `timeout -k 2 60 bash -c ...` in its own
process group, which is killed afterwards, so nothing is left behind (also on Ctrl-C).
Phases, repeated (at most 4 rounds) until the size no longer shrinks: (1) lines: classic ddmin, removing chunks of
lines at growing granularity; (2) tokens: the same over the C tokens (comments are dropped first; whitespace stays, tokens
that would fuse get a space); (3) with --simplify: every integer literal is tried as 0, 1, n/2 and every string literal as "".
Candidates of one granularity are evaluated --jobs (default 4) at a time; the first success in order is taken, so a run is
deterministic however the processes interleave. Results are cached by text. The reduced file goes to --out (default reduced.c)
and the last line is `DDMIN <bytes in> -> <bytes out> bytes (<lines> lines, <tokens> tokens), <N> predicate runs (<M> cached)`.
--keep-tmp keeps the scratch directories (.ddmin-<pid> in the current directory). Exit 0 reduced (or already minimal), 2 usage
or the original does not satisfy the commands.
"""
import argparse
import collections
import concurrent.futures
import hashlib
import os
import queue
import shlex
import shutil
import signal
import subprocess
import sys
import threading

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import mutate  # noqa: E402  (the C tokeniser lives there)

LIVE = set()
LIVE_LOCK = threading.Lock()


def kill_group(pid):
    try:
        os.killpg(pid, signal.SIGKILL)
    except OSError:
        pass


def kill_all(*_):
    with LIVE_LOCK:
        for pid in list(LIVE):
            kill_group(pid)
    if _:
        sys.exit(130)


def run_cmd(cmd, path, cwd, timeout=60):
    """Exit code of `cmd` with {} -> path (None on timeout); the whole process group is killed afterwards."""
    full = ['timeout', '-k', '2', str(timeout), 'bash', '-c', cmd.replace('{}', shlex.quote(path))]
    proc = subprocess.Popen(full, cwd=cwd, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                            start_new_session=True)
    with LIVE_LOCK:
        LIVE.add(proc.pid)
    try:
        rc = proc.wait()
    finally:
        kill_group(proc.pid)
        with LIVE_LOCK:
            LIVE.discard(proc.pid)
    return None if rc in (124, 137) else rc


class Tester:
    def __init__(self, pred, valid, jobs, base):
        self.pred, self.valid, self.jobs = pred, valid, max(1, jobs)
        self.slots = queue.Queue()
        for i in range(self.jobs):
            path = os.path.join(base, 's%d' % i)
            os.makedirs(path)
            self.slots.put(path)
        self.pool = concurrent.futures.ThreadPoolExecutor(self.jobs)
        self.cache = {}
        self.runs = self.cached = 0
        self.lock = threading.Lock()

    def one(self, text):
        slot = self.slots.get()
        try:
            cand = os.path.join(slot, 'cand.c')
            with open(cand, 'w', errors='surrogateescape') as handle:
                handle.write(text)
            ok = ((not self.valid or run_cmd(self.valid, cand, slot) == 0) and run_cmd(self.pred, cand, slot) == 0)
            for name in os.listdir(slot):
                full = os.path.join(slot, name)
                shutil.rmtree(full) if os.path.isdir(full) and not os.path.islink(full) else os.remove(full)
            return ok
        finally:
            self.slots.put(slot)

    def test_many(self, texts):
        """Booleans for the texts, evaluated in parallel (cached ones are not rerun)."""
        keys = [hashlib.sha1(t.encode(errors='surrogateescape')).hexdigest() for t in texts]
        todo = {}
        for key, text in zip(keys, texts):
            if key in self.cache:
                self.cached += 1
            else:
                todo.setdefault(key, text)
        futures = {key: self.pool.submit(self.one, text) for key, text in todo.items()}
        for key, future in futures.items():
            self.cache[key] = future.result()
            self.runs += 1
        return [self.cache[k] for k in keys]

    def first_success(self, texts):
        """Index of the first text that passes, or None; tested in batches of --jobs, the lowest index wins."""
        for start in range(0, len(texts), self.jobs):
            results = self.test_many(texts[start:start + self.jobs])
            for offset, ok in enumerate(results):
                if ok:
                    return start + offset
        return None


def ddmin(units, build, tester, label):
    """Minimise the list `units` (build(subset) -> candidate text, build(units) passes): remove chunks of growing
    granularity, the first passing complement wins."""
    n = 2
    while len(units) >= 2:
        size = -(-len(units) // n)
        chunks = [(i, min(i + size, len(units))) for i in range(0, len(units), size)]
        cands = [units[:a] + units[b:] for a, b in chunks]
        hit = tester.first_success([build(c) for c in cands])
        if hit is not None:
            units = cands[hit]
            n = max(n - 1, 2)
            sys.stderr.write('ddmin: %s -> %d units\n' % (label, len(units)))
        elif n >= len(units):
            break
        else:
            n = min(len(units), 2 * n)
    if len(units) == 1 and tester.test_many([build([])])[0]:
        units = []
    return units


def reduce_lines(text, tester):
    lines = text.splitlines(keepends=True)
    kept = ddmin(lines, lambda sub: ''.join(sub), tester, 'lines')
    return ''.join(kept)


def reduce_tokens(text, tester):
    tokens = mutate.tokenize(text)
    plain = [t for t in tokens if t[0] != 'comment']
    if len(plain) != len(tokens) and tester.test_many([mutate.render(plain)])[0]:
        tokens = plain
    units = [i for i, (kind, _) in enumerate(tokens) if kind in mutate.SIGNIFICANT]

    def build(subset):
        keep = set(subset)
        return mutate.render([t for i, t in enumerate(tokens) if i in keep or tokens[i][0] not in mutate.SIGNIFICANT])

    kept = ddmin(units, build, tester, 'tokens')
    return build(kept)


def simplify(text, tester):
    """Smaller literals: integers to 0, 1, n/2; strings to ""."""
    tokens = mutate.tokenize(text)
    changed = True
    while changed:
        changed = False
        for i, (kind, tok) in enumerate(tokens):
            options = []
            if kind == 'num':
                match = mutate.INT_RE.fullmatch(tok)
                if match:
                    body, suffix = match.groups()
                    n = int(body, 16 if body[:2] in ('0x', '0X') else 10)
                    options = [v + suffix for v in ('0', '1', str(n // 2)) if int(v) < n]
            elif kind == 'str' and tok[-2:] != '""' and tok.startswith('"'):
                options = ['""']
            if not options:
                continue
            cands = [mutate.render(tokens[:i] + [(kind, o)] + tokens[i + 1:]) for o in options]
            hit = tester.first_success(cands)
            if hit is not None:
                tokens[i] = (kind, options[hit])
                changed = True
                sys.stderr.write('ddmin: simplified %s -> %s\n' % (tok, options[hit]))
    return mutate.render(tokens)


def reduce_text(text, tester, do_simplify=False, rounds=4):
    for _ in range(rounds):
        before = len(text)
        text = reduce_lines(text, tester)
        text = reduce_tokens(text, tester)
        if do_simplify:
            text = simplify(text, tester)
        if len(text) >= before:
            break
    return reduce_lines(text, tester)


def selftest():
    failures = []

    def check(name, got, want):
        if got != want:
            failures.append(name)
            print('FAIL %s: got %r want %r' % (name, got, want))

    base = os.path.join(os.environ.get('DCC_ORCH_HOME') or os.path.expanduser('~/dcc-plan'), 'probe', 'selftest', 'ddmin-selftest')
    shutil.rmtree(base, ignore_errors=True)
    os.makedirs(base)
    source = ''.join('int v%d = %d; /* filler */\n' % (i, i) for i in range(150))
    source = source[:len(source) // 2] + 'int main(void)\n{\n  int needle = 7 + 1;\n  return needle;\n}\n' + source[len(source) // 2:]
    tester = Tester('grep -q "needle = " {}', None, 3, os.path.join(base, 'tmp'))
    out = reduce_text(source, tester)
    check('needle reduced', out.strip().count('\n'), 0)
    check('needle kept', 'needle = ' in out, True)
    check('runs counted', tester.runs > 0, True)
    gated = Tester('grep -q needle {}', 'python3 -c "import sys; sys.exit(0 if \'needle\' in open(sys.argv[1]).read() and sys.argv[1].endswith(\'.c\') else 1)" {}',
                   2, os.path.join(base, 'tmp2'))
    check('gate result', 'needle' in reduce_text('int needle;\nint x;\n', gated), True)
    simple = Tester('grep -q "n = [1-9]" {}', None, 2, os.path.join(base, 'tmp3'))
    check('simplify', simplify('int n = 100;\n', simple).strip(), 'int n = 1;')
    check('stray free', run_cmd('sleep 30 & sleep 0.1', os.path.join(base, 'x'), base, timeout=5), 0)
    check('timeout', run_cmd('sleep 30', os.path.join(base, 'x'), base, timeout=1), None)
    shutil.rmtree(base, ignore_errors=True)
    print('selftest: %s' % ('FAIL' if failures else 'ok'))
    return 1 if failures else 0


def main():
    if '--selftest' in sys.argv:
        return selftest()
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('input')
    parser.add_argument('--pred', required=True, help='shell command, exit 0 = the candidate {} still shows the bug')
    parser.add_argument('--out', default='reduced.c')
    parser.add_argument('--jobs', type=int, default=4)
    parser.add_argument('--valid-cmd', help='extra gate: shell command a candidate {} must pass as well')
    parser.add_argument('--simplify', action='store_true', help='also shrink integer and string literals')
    parser.add_argument('--keep-tmp', action='store_true')
    args = parser.parse_args()
    if '{}' not in args.pred or (args.valid_cmd and '{}' not in args.valid_cmd):
        parser.error('--pred and --valid-cmd must contain {} for the candidate file')
    if not 1 <= args.jobs <= 16:
        parser.error('--jobs 1..16')
    with open(args.input, errors='surrogateescape') as handle:
        text = handle.read()
    base = os.path.abspath('.ddmin-%d' % os.getpid())
    os.environ['DDMIN_DIR'] = os.path.dirname(os.path.abspath(args.input))
    signal.signal(signal.SIGINT, kill_all)
    signal.signal(signal.SIGTERM, kill_all)
    try:
        tester = Tester(args.pred, args.valid_cmd, args.jobs, base)
        if not tester.test_many([text])[0]:
            print('DDMIN: the original does not satisfy the predicate%s (exit 0 wanted from both)'
                  % (' and --valid-cmd' if args.valid_cmd else ''))
            return 2
        out = reduce_text(text, tester, args.simplify)
        with open(args.out, 'w', errors='surrogateescape') as handle:
            handle.write(out)
        print('DDMIN %d -> %d bytes (%d lines, %d tokens), %d predicate runs (%d cached) -> %s' % (
            len(text), len(out), len(out.splitlines()), sum(1 for k, _ in mutate.tokenize(out) if k in mutate.SIGNIFICANT),
            tester.runs, tester.cached, args.out))
        return 0
    finally:
        kill_all()
        if not args.keep_tmp:
            shutil.rmtree(base, ignore_errors=True)


if __name__ == '__main__':
    sys.exit(main())
