#!/usr/bin/env python3
"""genaddr.py --out DIR --count N [--seed S] [--jobs 4] SEEDDIR...

Generate programs that contain `*&x` for scalar locals/parameters. A seed program is copied with k occurrences of declared
variable names replaced by `(*&x)` (or the bare `*&x`); `*&E` is `E` in C, so any mutant clang accepts is equal to its seed.
Only seeds that include no local header are used; each mutant is checked with `clang -fsyntax-only -std=gnu99`.
Output: OUT/a000001.c ... and OUT/manifest.tsv (name, seed, wraps, form)."""
import argparse
import concurrent.futures
import os
import random
import re
import subprocess
import sys

TOKEN_RE = re.compile(r'''
    (?P<comment>/\*.*?\*/|//[^\n]*)
  | (?P<pp>^[ \t]*\#(?:\\\n|[^\n])*)
  | (?P<ws>[ \t\r\f\v]*\n|[ \t\r\f\v]+)
  | (?P<str>(?:L|u8|u|U)?"(?:\\.|[^"\\\n])*")
  | (?P<chr>(?:L|u|U)?'(?:\\.|[^'\\\n])*')
  | (?P<num>\.?[0-9](?:[eEpP][+-]|[\w.])*)
  | (?P<id>[A-Za-z_]\w*)
  | (?P<punct><<=|>>=|\.\.\.|->|\+\+|--|<<|>>|<=|>=|==|!=|&&|\|\||\+=|-=|\*=|/=|%=|&=|\|=|\^=|\#\#|[{}()\[\];,.<>+\-*/%&|^~!?:=\#@$`\\])
  | (?P<other>.)
''', re.X | re.S | re.M)
SIG = frozenset(('str', 'chr', 'num', 'id', 'punct', 'other'))
TYPEWORDS = frozenset('''char short int long unsigned signed float uint8_t uint16_t uint32_t int8_t int16_t int32_t
size_t ptrdiff_t'''.split())
SKIPPREV = frozenset(('.', '->', 'struct', 'union', 'enum', 'goto', 'sizeof'))


def tokenize(text):
    out, pos = [], 0
    while pos < len(text):
        m = TOKEN_RE.match(text, pos)
        out.append([m.lastgroup, m.group()])
        pos = m.end()
    return out


def declared_names(tokens, sig):
    """Names declared with a scalar type keyword in declarations and parameter lists."""
    names = set()
    for n, i in enumerate(sig):
        kind, text = tokens[i]
        if kind != 'id' or text in TYPEWORDS:
            continue
        prev = tokens[sig[n - 1]][1] if n else ''
        nxt = tokens[sig[n + 1]][1] if n + 1 < len(sig) else ''
        if nxt not in ('=', ';', ',', '[', ')'):
            continue
        if prev in TYPEWORDS:
            names.add(text)
        elif prev == '*' and n >= 2:
            back = n - 1
            while back > 0 and tokens[sig[back]][1] == '*':
                back -= 1
            if tokens[sig[back]][1] in TYPEWORDS:
                names.add(text)
        elif prev == ',':
            # a later declarator of `int a = 0, b;`: walk back to the statement start
            back = n - 1
            depth = 0
            while back >= 0:
                t = tokens[sig[back]][1]
                if t in (';', '{', '}'):
                    break
                if t == ')':
                    depth += 1
                elif t == '(':
                    if depth == 0:
                        break
                    depth -= 1
                back -= 1
            first = tokens[sig[back + 1]][1] if back + 1 < len(sig) else ''
            if first in TYPEWORDS or first in ('static', 'const', 'volatile', 'register'):
                names.add(text)
    return names


def occurrences(tokens, sig, names):
    out = []
    for n, i in enumerate(sig):
        kind, text = tokens[i]
        if kind != 'id' or text not in names:
            continue
        prev = tokens[sig[n - 1]][1] if n else ''
        nxt = tokens[sig[n + 1]][1] if n + 1 < len(sig) else ''
        if prev in SKIPPREV or prev in TYPEWORDS or prev == '*' and n >= 2 and tokens[sig[n - 2]][1] in TYPEWORDS:
            continue
        if nxt in ('(', ':'):
            continue
        out.append(i)
    return out


def clang_ok(path):
    try:
        return subprocess.run(['clang', '-fsyntax-only', '-std=gnu99', '-Wno-everything', path], stdin=subprocess.DEVNULL,
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=60).returncode == 0
    except (OSError, subprocess.TimeoutExpired):
        return False


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('seeds', nargs='+')
    ap.add_argument('--out', required=True)
    ap.add_argument('--count', type=int, default=1000)
    ap.add_argument('--seed', type=int, default=1)
    ap.add_argument('--jobs', type=int, default=4)
    args = ap.parse_args()
    rng = random.Random(args.seed)
    paths = []
    for d in args.seeds:
        if os.path.isfile(d):
            paths.append(d)
            continue
        for top, _, names in os.walk(d):
            paths.extend(os.path.join(top, n) for n in names if n.endswith('.c'))
    paths.sort()
    rng.shuffle(paths)
    os.makedirs(args.out, exist_ok=True)
    for n in os.listdir(args.out):
        if re.fullmatch(r'a\d{6}\.c', n) or n == 'manifest.tsv' or n.startswith('stage'):
            os.remove(os.path.join(args.out, n))
    kept = []
    pool = concurrent.futures.ThreadPoolExecutor(args.jobs)
    pos = 0
    while len(kept) < args.count and pos < len(paths):
        batch, staged = [], []
        while len(batch) < 64 and pos < len(paths):
            path = paths[pos]
            pos += 1
            try:
                text = open(path, errors='surrogateescape').read()
            except OSError:
                continue
            if '#include "' in text or len(text) > 60000:
                continue
            tokens = tokenize(text)
            sig = [i for i, t in enumerate(tokens) if t[0] in SIG]
            names = declared_names(tokens, sig)
            occ = occurrences(tokens, sig, names)
            if not occ:
                continue
            wraps = rng.choice((1, 2, 4, 8, 16, 1000))
            chosen = occ if wraps >= len(occ) else rng.sample(occ, wraps)
            bare = rng.random() < 0.4
            for i in chosen:
                tokens[i][1] = ('*&' if bare else '(*&') + tokens[i][1] + ('' if bare else ')')
            stage = os.path.join(args.out, 'stage%03d.c' % len(batch))
            with open(stage, 'w', errors='surrogateescape') as h:
                h.write(''.join(t[1] for t in tokens))
            batch.append((path, len(chosen), 'bare' if bare else 'paren'))
            staged.append(stage)
        ok = list(pool.map(clang_ok, staged))
        for item, stage, good in zip(batch, staged, ok):
            if good and len(kept) < args.count:
                final = os.path.join(args.out, 'a%06d.c' % (len(kept) + 1))
                os.replace(stage, final)
                kept.append((os.path.basename(final),) + item)
            else:
                os.remove(stage)
    pool.shutdown()
    with open(os.path.join(args.out, 'manifest.tsv'), 'w') as h:
        h.write('name\tseed\twraps\tform\n')
        for row in kept:
            h.write('%s\t%s\t%d\t%s\n' % row)
    print('GENADDR %d mutants in %s (%d seeds tried)' % (len(kept), args.out, pos))
    return 0 if len(kept) == args.count else 1


if __name__ == '__main__':
    sys.exit(main())
