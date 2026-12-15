#!/usr/bin/env python3
"""mutate.py <seed.c|dir> --out DIR [--count N] [--seed S] [--ops token-delete,token-dup,stmt-dup,ident-swap,paren-del,const-change]
             [--valid-only] [--no-check] [--jobs 4] [--selftest]

Deterministic mutant generator for compiler robustness / diagnostics comparisons. The seed is one .c file or a directory (every
.c below it, sorted; each mutant picks a seed file and an op with a PRNG seeded by --seed, default 1, so the same arguments give
the same mutants). C is tokenised simply (comments, preprocessor lines, string/char literals, numbers, identifiers,
punctuators, whitespace; the tokens concatenate back to the exact source). Preprocessor lines and comments are never mutated.
Ops (each applies to one random place):
  token-delete  remove one token            token-dup    repeat one token after itself
  stmt-dup      repeat a whole `...;` statement (inside braces) after itself
  ident-swap    rename one identifier occurrence to another identifier of the same file (keywords are left alone)
  paren-del     delete one parenthesis, or a matching ( ) pair (half of the time each)
  const-change  replace an integer literal (n+1, n-1, 0, 1, n*2, n/2, 255, 65535, 2147483647, 4294967295, keeps u/l suffix)
Mutants are written as OUT/m000001.c, m000002.c, ... (8.3 names) and described in OUT/manifest.tsv:
  name, seed file (absolute), op, line:col of the change, detail, valid (yes/no/unchecked). `valid` is whether
  `clang -fsyntax-only -std=gnu99 -Wno-everything -I <seed dir>` accepts the mutant (checked with --jobs parallel clang runs;
  --no-check skips it). Default keeps every mutant, valid or not (invalid ones exercise diagnostics); --valid-only keeps only
  accepted ones, generating more candidates until --count (default 100) are kept (at most 100 x count candidates).
Compile a mutant with `-I <seed dir>` when the seed includes local headers. Prints the op histogram and the valid fraction.
"""
import argparse
import concurrent.futures
import hashlib
import os
import random
import re
import subprocess
import sys

OPS = ('token-delete', 'token-dup', 'stmt-dup', 'ident-swap', 'paren-del', 'const-change')
KEYWORDS = frozenset('''auto break case char const continue default do double else enum extern float for goto if inline int
long register restrict return short signed sizeof static struct switch typedef union unsigned void volatile while _Bool
_Complex _Alignas _Alignof _Atomic _Generic _Noreturn _Static_assert _Thread_local'''.split())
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
SIGNIFICANT = frozenset(('str', 'chr', 'num', 'id', 'punct', 'other'))
INT_RE = re.compile(r'(0[xX][0-9a-fA-F]+|[0-9]+)([uUlL]*)')
CONSTS = ('0', '1', '255', '65535', '2147483647', '4294967295')


def tokenize(text):
    """-> [(kind, text)]; ''.join(texts) == text."""
    tokens, pos = [], 0
    while pos < len(text):
        match = TOKEN_RE.match(text, pos)
        tokens.append((match.lastgroup, match.group()))
        pos = match.end()
    return tokens


def render(tokens):
    """Concatenate (kind, text) tokens, adding a space where two kept tokens would otherwise fuse into one."""
    out = []
    for _, text in tokens:
        if out and text:
            last = out[-1][-1:]
            if (last.isalnum() or last == '_') and (text[0].isalnum() or text[0] == '_' or text[0] == '.') \
                    or (last == text[0] and last in '+-&|<>=#'):
                out.append(' ')
        out.append(text)
    return ''.join(out)


def position(tokens, index):
    text = ''.join(t for _, t in tokens[:index])
    return '%d:%d' % (text.count('\n') + 1, len(text) - (text.rfind('\n') + 1) + 1)


def significant(tokens):
    return [i for i, (kind, _) in enumerate(tokens) if kind in SIGNIFICANT]


def statements(tokens):
    """[(start, end)] token index ranges (inclusive) of `...;` statements at brace depth >= 1, not inside parentheses."""
    out, depth, paren, start = [], 0, 0, None
    for i, (kind, text) in enumerate(tokens):
        if kind not in SIGNIFICANT:
            continue
        if kind == 'punct':
            if text == '(':
                paren += 1
            elif text == ')':
                paren = max(0, paren - 1)
            elif text == '{':
                depth += 1
                start = None
                continue
            elif text == '}':
                depth = max(0, depth - 1)
                start = None
                continue
            elif text == ';' and paren == 0:
                if depth >= 1 and start is not None:
                    out.append((start, i))
                start = None
                continue
        if start is None:
            start = i
    return out


def const_replacements(text):
    match = INT_RE.fullmatch(text)
    if not match:
        return []
    body, suffix = match.groups()
    n = int(body, 16 if body[:2] in ('0x', '0X') else 10)
    values = [str(n + 1), str(max(0, n - 1)), str(n * 2), str(n // 2)] + list(CONSTS)
    return [v + suffix for v in values if v != text and v + suffix != text]


def apply_op(op, tokens, rng):
    """-> (new token list, token index, detail) or None when the op has no place to apply."""
    sig = significant(tokens)
    if op == 'token-delete' and sig:
        i = rng.choice(sig)
        return tokens[:i] + tokens[i + 1:], i, 'deleted %r' % tokens[i][1]
    if op == 'token-dup' and sig:
        i = rng.choice(sig)
        return tokens[:i + 1] + [('ws', ' ')] + tokens[i:i + 1] + tokens[i + 1:], i, 'duplicated %r' % tokens[i][1]
    if op == 'stmt-dup':
        found = statements(tokens)
        if found:
            a, b = rng.choice(found)
            return tokens[:b + 1] + [('ws', ' ')] + tokens[a:b + 1] + tokens[b + 1:], a, 'duplicated %d tokens' % (b - a + 1)
    if op == 'ident-swap':
        ids = [i for i in sig if tokens[i][0] == 'id' and tokens[i][1] not in KEYWORDS]
        names = sorted({tokens[i][1] for i in ids})
        if len(names) >= 2:
            i = rng.choice(ids)
            other = rng.choice([n for n in names if n != tokens[i][1]])
            return tokens[:i] + [('id', other)] + tokens[i + 1:], i, '%s -> %s' % (tokens[i][1], other)
    if op == 'paren-del':
        parens = [i for i in sig if tokens[i][1] in '()' and tokens[i][0] == 'punct']
        if parens:
            i = rng.choice(parens)
            if rng.random() < 0.5:
                return tokens[:i] + tokens[i + 1:], i, 'deleted %r' % tokens[i][1]
            step, depth, j = (1 if tokens[i][1] == '(' else -1), 0, i
            while 0 <= j < len(tokens):
                if tokens[j][0] == 'punct' and tokens[j][1] in '()':
                    depth += 1 if (tokens[j][1] == '(') == (step == 1) else -1
                    if depth == 0:
                        break
                j += step
            if 0 <= j < len(tokens) and j != i:
                lo, hi = min(i, j), max(i, j)
                return tokens[:lo] + tokens[lo + 1:hi] + tokens[hi + 1:], lo, 'deleted pair'
            return tokens[:i] + tokens[i + 1:], i, 'deleted %r' % tokens[i][1]
    if op == 'const-change':
        nums = [i for i in sig if tokens[i][0] == 'num' and const_replacements(tokens[i][1])]
        if nums:
            i = rng.choice(nums)
            new = rng.choice(const_replacements(tokens[i][1]))
            return tokens[:i] + [('num', new)] + tokens[i + 1:], i, '%s -> %s' % (tokens[i][1], new)
    return None


def generate(seeds, ops, rng, count, known):
    """Up to `count` distinct mutants: list of (text, seed path, op, 'line:col', detail)."""
    out = []
    tries = 0
    while len(out) < count and tries < count * 50:
        tries += 1
        path, tokens = seeds[rng.randrange(len(seeds))]
        order = list(ops)
        rng.shuffle(order)
        for op in order:
            got = apply_op(op, tokens, rng)
            if got:
                break
        else:
            continue
        new, index, detail = got
        text = render(new)
        digest = hashlib.sha1(text.encode()).hexdigest()
        if digest in known or text == render(tokens):
            continue
        known.add(digest)
        out.append((text, path, op, position(tokens, min(index, len(tokens) - 1)), detail))
    return out


def clang_ok(path, include):
    try:
        return subprocess.run(['clang', '-fsyntax-only', '-std=gnu99', '-Wno-everything', '-I', include, path],
                              stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                              timeout=60).returncode == 0
    except (OSError, subprocess.TimeoutExpired):
        return False


def selftest():
    failures = []

    def check(name, got, want):
        if got != want:
            failures.append(name)
            print('FAIL %s: got %r want %r' % (name, got, want))

    src = '#include <stdio.h>\n  #define X 1 \\\n  + 2\nint f(int a) { /* c */ return a + 0x1F; } // t\nchar *s = "a\\"b";\n'
    toks = tokenize(src)
    check('roundtrip', ''.join(t for _, t in toks), src)
    check('pp kinds', [k for k, _ in toks if k == 'pp'], ['pp', 'pp'])
    check('comment', [t for k, t in toks if k == 'comment'], ['/* c */', '// t'])
    check('string', [t for k, t in toks if k == 'str'], ['"a\\"b"'])
    check('num', [t for k, t in toks if k == 'num'], ['0x1F'])
    check('render fuse', render([('id', 'a'), ('id', 'b')]), 'a b')
    check('render plus', render([('punct', '+'), ('punct', '+')]), '+ +')
    check('stmts', len(statements(tokenize('int f(void){ int a; for(a=0;a<2;a++) g(a); {h();} }'))), 3)
    check('const', const_replacements('7u')[:2], ['8u', '6u'])
    check('const float', const_replacements('1.5'), [])
    body = 'int g(int a, int b)\n{\n    int c = (a + b) * 3;\n    c += a;\n    return c - 1;\n}\n'
    seeds = [('s.c', tokenize(body))]
    for op in OPS:
        got = generate(seeds, [op], random.Random(3), 4, set())
        check('op ' + op, len(got) >= 1 and all(m[2] == op and m[0] != body for m in got), True)
    one = generate(seeds, OPS, random.Random(7), 12, set())
    two = generate(seeds, OPS, random.Random(7), 12, set())
    check('deterministic', one, two)
    check('distinct', len({m[0] for m in one}), len(one))
    pair = apply_op('paren-del', tokenize('x = (a + (b)) * c;'), random.Random(1))
    check('paren result', pair is not None, True)
    print('selftest: %s' % ('FAIL' if failures else 'ok'))
    return 1 if failures else 0


def main():
    if '--selftest' in sys.argv:
        return selftest()
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('source', metavar='seed.c|dir', help='a .c file or a directory of them')
    parser.add_argument('--out', required=True, metavar='DIR')
    parser.add_argument('--count', type=int, default=100)
    parser.add_argument('--seed', dest='prng', type=int, default=1, help='PRNG seed (default 1)')
    parser.add_argument('--ops', default=','.join(OPS))
    parser.add_argument('--valid-only', action='store_true')
    parser.add_argument('--no-check', action='store_true', help='do not run clang (valid column "unchecked")')
    parser.add_argument('--jobs', type=int, default=4)
    return run(parser.parse_args(), parser)


def run(args, parser):
    prng = args.prng
    ops = args.ops.split(',')
    bad = [o for o in ops if o not in OPS]
    if bad:
        parser.error('unknown op(s) %s; known: %s' % (bad, ', '.join(OPS)))
    if args.valid_only and args.no_check:
        parser.error('--valid-only needs the clang check')
    if os.path.isdir(args.source):
        paths = sorted(os.path.join(t, n) for t, _, ns in os.walk(args.source) for n in ns if n.endswith('.c'))
    elif os.path.isfile(args.source):
        paths = [args.source]
    else:
        parser.error('%s: no such file or directory' % args.source)
    if not paths:
        parser.error('no .c seed files')
    seeds = []
    for path in paths:
        with open(path, errors='surrogateescape') as handle:
            seeds.append((os.path.abspath(path), tokenize(handle.read())))
    os.makedirs(args.out, exist_ok=True)
    for name in os.listdir(args.out):
        if re.fullmatch(r'm\d{6}\.c', name) or name == 'manifest.tsv':
            os.remove(os.path.join(args.out, name))
    rng, known = random.Random(prng), set()
    kept, tried, valid_count = [], 0, 0
    pool = concurrent.futures.ThreadPoolExecutor(max(1, args.jobs))
    while len(kept) < args.count and tried < args.count * 100:
        batch = generate(seeds, ops, rng, args.count - len(kept) if not args.valid_only else max(8, args.count - len(kept)),
                         known)
        if not batch:
            break
        tried += len(batch)
        staged = []
        for k, (text, path, op, pos, detail) in enumerate(batch):
            name = os.path.join(args.out, 'stage%03d.c' % k)
            with open(name, 'w', errors='surrogateescape') as handle:
                handle.write(text)
            staged.append(name)
        if args.no_check:
            states = ['unchecked'] * len(batch)
        else:
            results = list(pool.map(lambda x: clang_ok(x[0], os.path.dirname(x[1])), zip(staged, [b[1] for b in batch])))
            states = ['yes' if r else 'no' for r in results]
        for item, state, name in zip(batch, states, staged):
            if len(kept) < args.count and (state != 'no' or not args.valid_only):
                final = os.path.join(args.out, 'm%06d.c' % (len(kept) + 1))
                os.replace(name, final)
                kept.append((os.path.basename(final),) + item[1:] + (state,))
            else:
                os.remove(name)
    pool.shutdown()
    with open(os.path.join(args.out, 'manifest.tsv'), 'w') as handle:
        handle.write('name\tseed\top\tline:col\tdetail\tvalid\n')
        for name, path, op, pos, detail, state in kept:
            handle.write('%s\t%s\t%s\t%s\t%s\t%s\n' % (name, path, op, pos, detail, state))
    hist = {op: sum(1 for k in kept if k[2] == op) for op in ops}
    print('MUTATE %d mutants in %s (seed %d, %d candidates generated)' % (len(kept), args.out, prng, tried))
    print('OPS ' + ' '.join('%s=%d' % (op, n) for op, n in hist.items()))
    if not args.no_check and kept:
        valid = sum(1 for k in kept if k[5] == 'yes')
        print('VALID %d/%d (%.0f%%) accepted by clang -fsyntax-only -std=gnu99' % (valid, len(kept), 100.0 * valid / len(kept)))
    return 0 if len(kept) == args.count else 1


if __name__ == '__main__':
    sys.exit(main())
