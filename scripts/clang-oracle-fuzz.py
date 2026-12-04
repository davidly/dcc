#!/usr/bin/env python3
"""Differential fuzzer for dcc whose expected output comes from the host C
compiler.

Each seed generates one C program (scripts/clang_oracle_gen.py): helper and
test functions over fixed-width integers, arrays, structs, unions, bit-fields
and pointers, with loops, switches, nested-block locals, gotos, calls,
recursion, calls through function pointers and tables of them, comma
expressions, pointer differences and variadic calls, including objects larger
than an 8-bit displacement or index. Programs also use the rest of the C89
that dcc compiles and the C99 and C11 additions it documents: `_Bool`,
variable-length arrays, compound literals, designated initialisers, anonymous
members, declarations after statements, old-style definitions, `register`,
`const` and `volatile`, typedefs, enumeration and character constants, macros
and string literals. Each program gets a random subset of those extended
constructs, so one that dcc rejects does not fail every program. The same
source is compiled by the host compiler and by dcc, and the two outputs are
compared. Integer and float campaigns also run preprocessing and parser
probes on one seed for each family of probes.

A program is used only when a host build with the checking layer, ASan and
UBSan reports nothing that is undefined or that would differ with dcc's
16-bit int; tripped operations are repaired and the program is checked again.
So a mismatch is a dcc defect, not a porting difference.

  clang-oracle-fuzz.py --seeds 1-200                 fuzz, production configs
  clang-oracle-fuzz.py --seeds 1-200 --configs modes also debug and no-narrow builds
  clang-oracle-fuzz.py --seeds 1-200 --configs all   also force every MIR candidate
  clang-oracle-fuzz.py --gen frontend --seeds 1-20 fuzz preprocessing and parsing
  clang-oracle-fuzz.py --seeds 1-200 --off vla,bool  leave constructs out by name
  clang-oracle-fuzz.py --seeds 1-200 --off extended  the programs of earlier versions
  clang-oracle-fuzz.py --seeds 1-200 --no-swarm      every construct in every program
  clang-oracle-fuzz.py --reduce 17 --config nopeep   shrink seed 17's failure
  clang-oracle-fuzz.py --generate 17 prog.c          only write seed 17's program
  clang-oracle-fuzz.py --list-configs

A failing seed keeps its source, any generated headers, t.expected and
each failing config's output. An output line is a call number and the returned
value, or 0x4000 + the call number and a checksum of every global after that
call. A campaign ends with its tally and one line for each cause of failure,
with the seeds that hit it. A seed names a program only together with
--tests, --size, --depth, --off and --no-swarm.
"""
from __future__ import annotations

import argparse
import concurrent.futures
from contextlib import contextmanager
import copy
from dataclasses import replace
from datetime import datetime
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import clang_oracle_gen as gen  # noqa: E402
import clang_oracle_frontend_gen as frontend  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
# -ffp-contract=off: clang would otherwise fuse a*b+c into one rounding
HOST_FLAGS = ['-std=gnu99', '-w', '-fsigned-char', '-fno-common', '-ffp-contract=off']
SANITIZE = ['-fsanitize=address,undefined', '-fno-sanitize-recover=all']
# Older Linux/WSL ASan runtimes can crash before main in PIE executables.
if sys.platform.startswith('linux'):
    SANITIZE += ['-fno-pie', '-no-pie']

CANDIDATES = ['homed', 'homed-lazy', 'hybrid', 'regional', 'spilled-baseline', 'spilled-all',
              'spilled-all-no-prepack', 'spilled-address-remat', 'spilled-boolean-phi-branch',
              'spilled-boolean-phi-branch-no-prepack', 'spilled-global-argument',
              'spilled-phi-slot', 'spilled-promoted-local-slot', 'spilled-rhs-forward',
              'spilled-stable-local', 'spilled-stable-pointer-argument',
              'spilled-stack-argument', 'spilled-store-address', 'spilled-wide-binary-lhs']
DIAGNOSTIC_ENV = ('DCC_MIR_NO_EXACT', 'DCC_MIR_SELECT_CANDIDATE', 'DCC_MIR_PREFER_REGIONAL',
                  'DCC_MIR_SELECT_FUNCTION', 'DCC_FORCE_STACK_CHECK')


class Config:
    def __init__(self, name, env, peep, stack_check, production, options=()):
        self.name, self.env, self.peep, self.stack_check = name, env, peep, stack_check
        self.production = production
        self.options = tuple(options)   # further dccmake settings


# Shipped compiler modes that select other code generation than the
# production configurations: full debug metadata disables dccpeep and uses
# conservative code, and -fno-narrow turns the byte-narrowing passes off.
MODES = ('debug', 'nonarrow', 'nonarrow-peep')


def all_configs():
    out = []
    for peep in (False, True):
        tag = 'peep' if peep else 'nopeep'
        out.append(Config(tag, {}, peep, True, True))
        out.append(Config(tag + '-nosc', {}, peep, False, True))
    out.append(Config('debug', {}, False, True, False, ['dcc-debug=true']))
    out.append(Config('nonarrow', {}, False, True, False, ['dcc-no-narrow=true']))
    out.append(Config('nonarrow-peep', {}, True, True, False, ['dcc-no-narrow=true']))
    for peep in (False, True):
        tag = 'peep' if peep else 'nopeep'
        out.append(Config('noexact-' + tag, {'DCC_MIR_NO_EXACT': '1'}, peep, True, False))
        for cand in CANDIDATES:
            env = {'DCC_MIR_NO_EXACT': '1'}
            if cand == 'regional':
                env['DCC_MIR_PREFER_REGIONAL'] = '1'
            else:
                env['DCC_MIR_SELECT_CANDIDATE'] = cand
            out.append(Config('%s-%s' % (cand, tag), env, peep, True, False))
    return out


CONFIGS = {c.name: c for c in all_configs()}


def select_configs(text):
    if text == 'production':
        return [c for c in CONFIGS.values() if c.production]
    if text == 'modes':
        return [c for c in CONFIGS.values() if c.production or c.name in MODES]
    if text == 'default':
        return [c for c in CONFIGS.values() if c.production or c.name.startswith('noexact-')]
    if text == 'all':
        return list(CONFIGS.values())
    return [CONFIGS[name] for name in text.split(',')]


# ------------------------------------------------------------- host oracle

def host_build(source, exe, flags, timeout=120):
    command = ['clang', *HOST_FLAGS, *flags, str(source), '-o', str(exe)]
    try:
        r = subprocess.run(command, capture_output=True, text=True, timeout=timeout)
    except subprocess.TimeoutExpired:
        # Some small bounded loop nests cause pathological -O2 unrolling
        # (float seeds 167902 and 177113). Keep the optimized oracle, but
        # retry without that pass; O0 and sanitizer agreement still applies.
        if '-O2' not in flags or '-fno-unroll-loops' in flags:
            return False, 'host compiler timed out after %d s' % timeout
        try:
            r = subprocess.run([*command, '-fno-unroll-loops'],
                               capture_output=True, text=True, timeout=timeout)
        except subprocess.TimeoutExpired:
            return False, 'host compiler timed out after %d s with loop unrolling disabled' % timeout
    return r.returncode == 0, r.stderr


def host_exec(exe, timeout):
    try:
        r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=timeout,
                           stdin=subprocess.DEVNULL)
    except subprocess.TimeoutExpired:
        return None, '', 'timeout'
    return r.returncode, r.stdout, r.stderr


def checked_run(prog, work, timeout, sanitize=True):
    """(status, detail, output) of the checked build: ok, trips, or invalid."""
    src = work / 'check.c'
    src.write_text(gen.render(prog, checked=True))
    flags = ['-O1', *SANITIZE] if sanitize else ['-O0']
    ok, err = host_build(src, work / 'check.host', flags)
    if not ok:
        return 'invalid', 'checked build does not compile: ' + err[:400], ''
    code, out, err = host_exec(work / 'check.host', timeout)
    if code is None:
        return 'invalid', 'checked build timed out', ''
    if code != 0:
        return 'invalid', 'checked build failed: ' + err.strip()[-400:], ''
    trips = [int(x) for x in re.findall(r'TRIP (\d+)', err)]
    if trips:
        return 'trips', trips, out
    return 'ok', None, out


def host_oracle(prog, work, repair=True, strict=True, timeout=10, rounds=40):
    """Repair prog until it is defined, then return (expected output, None),
    or (None, reason) when it cannot be used.

    The natural source must agree with the checked build or the frontend
    probe expectations. Strict also requires agreement at -O0 and under
    sanitizers. The reducer validates candidates without strict and its
    result with it."""
    work.mkdir(parents=True, exist_ok=True)
    is_frontend = isinstance(prog, frontend.Program)
    if is_frontend:
        checked_out = prog.expected()
    else:
        for _ in range(rounds):
            status, detail, checked_out = checked_run(prog, work, timeout, sanitize=strict)
            if status == 'ok':
                break
            if status == 'invalid':
                return None, detail
            if not repair:
                return None, 'trips'
            left = gen.repair(prog, detail)
            if left:
                return None, 'unrepairable trips %s' % sorted(left)
        else:
            return None, 'still tripping after %d repairs' % rounds
    src = work / 't.c'
    write_program(prog, src, title=', seed %s' % prog.seed)
    # clang proves at compile time what no run can: an object modified twice,
    # or modified and read, with no sequence point between; a value returning
    # function that can fall off its end; and a local read before anything
    # is stored in it. It also accepts newer C than dcc claims to, which must
    # not be mistaken for a dcc rejection
    lint = subprocess.run(['clang', '-std=gnu99', '-fsigned-char', '-fsyntax-only',
                           '-Wno-everything', '-Werror=unsequenced', '-Werror=return-type',
                           '-Werror=uninitialized', '-Werror=sometimes-uninitialized',
                           '-Werror=c23-extensions',
                           str(src)], capture_output=True, text=True)
    if lint.returncode != 0:
        return None, 'not well defined: ' + lint.stderr.strip().splitlines()[0][-160:]
    builds = [('O2', ['-O2'])]
    if strict:
        builds += [('O0', ['-O0']), ('san', ['-O1', *SANITIZE])]
    outputs = []
    for tag, flags in builds:
        ok, err = host_build(src, work / ('t.%s.host' % tag), flags)
        if not ok:
            return None, 'natural build (%s) does not compile: %s' % (tag, err[:400])
        code, out, err = host_exec(work / ('t.%s.host' % tag), timeout)
        if code != 0:
            return None, 'natural build (%s) failed: %s' % (tag, (err or 'timeout')[-300:])
        outputs.append(out)
    if any(o != outputs[0] for o in outputs):
        return None, 'host builds disagree'
    if checked_out != outputs[0]:
        return None, ('host output disagrees with frontend expectations' if is_frontend
                      else 'host builds disagree')
    (work / 't.expected').write_text(outputs[0])
    return outputs[0], None


# ----------------------------------------------------------------- dcc side

def dcc_run(source, build, cfg, args):
    """(kind, detail, output) of building and running source with dcc.
    kind: ok, COMPILE, CRASH, BUILD, BUILD-HANG, VERIFY, RUN-HANG or TOOBIG."""
    shutil.rmtree(build, ignore_errors=True)
    env = dict(os.environ)
    for key in DIAGNOSTIC_ENV:
        env.pop(key, None)
    env.update(cfg.env)
    cmd = [str(REPO / 'dccmake'), 'dcc-input=%s' % source, 'dcc-output=T',
           'dcc-build-dir=%s' % build, 'dcc-peep=%s' % ('true' if cfg.peep else 'false'),
           'dcc-stack-check=%s' % ('true' if cfg.stack_check else 'false'),
           'dcc-stack-bytes=%d' % args.stack, 'dcc-floatio=true', 'dcc-flongio=true',
           *cfg.options, 'ntvcm-tool=%s' % args.emulator]
    try:
        # a diagnostic can quote the bytes of a string literal
        r = subprocess.run(cmd, cwd=REPO, env=env, stdin=subprocess.DEVNULL,
                           capture_output=True, text=True, errors='replace',
                           timeout=args.build_timeout)
    except subprocess.TimeoutExpired:
        return 'BUILD-HANG', 'build ran past %d s' % args.build_timeout, ''
    log = r.stdout + r.stderr
    if r.returncode != 0:
        lines = [ln for ln in log.splitlines() if not ln.startswith('+')]
        errors = [ln for ln in lines if 'error' in ln.lower() or 'fatal' in ln.lower()
                  or 'MIR' in ln]
        first = (errors or lines or ['build failed'])[0].strip()
        crashed = re.match(r"command failed: '(?:[^']*/)?(dcc|dccpeep)'", first)
        if crashed and not errors:
            # the tool was killed, or gave up without saying why
            return 'CRASH', '%s stopped without a diagnostic' % crashed.group(1), log
        first = first.replace(str(source) + ':', '')
        if args.gen == 'frontend':
            first = first.replace(str(source.parent) + os.sep, '', 1)
        if 'error DCC' in first or 'dcc: fatal' in first or 'MIR' in first:
            return 'COMPILE', first[:200], log
        if 'program too large' in log or 'code segment too large' in log:
            # over 64K: a limit of the target, not a defect
            return 'TOOBIG', 'program does not fit in 64K', log
        return 'BUILD', first[:200], log
    verify = re.search(r'^; MIR \S+: (instruction \d+ .*)$', log, re.M)
    if verify:
        # dcc reported invalid MIR and still produced a program
        return 'VERIFY', re.sub(r'\d+', 'N', verify.group(1))[:120], log
    try:
        run = subprocess.run([args.emulator, '-s:0', 'T.COM'], cwd=build,
                             stdin=subprocess.DEVNULL, capture_output=True, timeout=args.timeout)
    except subprocess.TimeoutExpired:
        return 'RUN-HANG', 'ran past %d s' % args.timeout, ''
    return 'ok', '', run.stdout.decode('latin-1').replace('\r', '')


def judge(kind, detail, output, expected, max_wrong=6):
    if kind != 'ok':
        return kind, detail
    if output == expected:
        return 'ok', ''
    if 'stack overflow' in output:
        return 'STACK', 'stack overflow'
    if 'out of ram' in output or 'too large to fit in memory' in output:
        # the runtime's start-up check, or the emulator refusing the image:
        # code and stack do not fit in the TPA
        return 'TOOBIG', 'program does not fit in memory'
    want, got = expected.splitlines(), output.splitlines()
    wrong = [w.split()[0] for w, g in zip(want, got) if w != g]
    if len(got) != len(want):
        return 'MISMATCH', '%d of %d lines printed, first wrong %s' % (
            len(got), len(want), wrong[0] if wrong else 'none')
    return 'MISMATCH', 'lines %s' % ' '.join(wrong[:max_wrong])


def signature(kind, detail):
    """What a reduction must preserve."""
    if kind in ('COMPILE', 'CRASH', 'BUILD', 'VERIFY'):
        m = re.search(r'(DCC-[A-Z]\d+: .*?)(?: near |$)', detail)
        if m:
            return kind, m.group(1)
        return kind, re.sub(r'\d+', 'N', re.sub(r'function \w+', 'function F', detail))[-70:]
    return kind, ''


# --------------------------------------------------------------------- fuzz

def make_program(seed, args):
    if args.gen == 'frontend':
        return frontend.generate(seed, off=args.off)
    return gen.generate(seed, tests=args.tests, size=args.size, depth=args.depth,
                        off=args.off, swarm=not args.no_swarm)


def write_program(prog, path, title='', *, export=False):
    if isinstance(prog, frontend.Program):
        headers = [(path.with_name(name), body) for name, body in prog.headers()]
        if export:
            for header, body in headers:
                if (header == path or header.is_symlink() or
                        (header.exists() and (not header.is_file() or
                                              header.read_bytes() != body.encode('ascii')))):
                    raise FileExistsError(f'generated header conflicts with {header}')
        for header, body in headers:
            if not export or not header.exists():
                header.write_bytes(body.encode('ascii'))
        source = frontend.render(prog, title=title)
    else:
        source = gen.render(prog, title=title)
    path.write_text(source)


def run_seed(seed, args, configs):
    work = args.work / str(seed)
    shutil.rmtree(work, ignore_errors=True)
    work.mkdir(parents=True)
    try:
        prog = make_program(seed, args)
        expected, reason = host_oracle(prog, work)
    except Exception as exc:  # a generator defect must not stop the campaign
        return seed, 'GENERATOR', {'-': ('GENERATOR', str(exc)[:200] or repr(exc))}
    if expected is None:
        if not args.keep:
            shutil.rmtree(work, ignore_errors=True)
        return seed, 'INVALID', {'-': ('INVALID', reason)}
    is_frontend = isinstance(prog, frontend.Program)
    logged = set() if is_frontend else gen.known_shapes(prog)
    if logged:
        # the generator steers round these, but a repair can rebuild one
        if not args.keep:
            shutil.rmtree(work, ignore_errors=True)
        return seed, 'INVALID', {'-': ('INVALID', 'repair made a logged shape: %s'
                                       % ','.join(sorted(logged)))}
    failures = {}
    checked = {cfg.name: cfg.stack_check for cfg in configs}
    for cfg in configs:
        build = work / cfg.name
        kind, detail, output = dcc_run(work / 't.c', build, cfg, args)
        kind, detail = judge(kind, detail, output, expected,
                            max_wrong=None if is_frontend else 6)
        shutil.rmtree(build, ignore_errors=True)
        if kind != 'ok':
            failures[cfg.name] = (kind, detail)
            if output:
                (work / ('out-%s.txt' % cfg.name)).write_text(output)
    if any(v[0] == 'STACK' for k, v in failures.items() if checked[k]):
        # past its stack limit a program has no defined behavior; a build
        # without the check overruns silently, wrong or never ending
        failures = {k: v for k, v in failures.items() if checked[k]}
    if not failures and not args.keep:
        shutil.rmtree(work, ignore_errors=True)
    return seed, 'FAIL' if failures else 'ok', failures


def summarize(failures):
    """Group a seed's failing configs by (kind, detail)."""
    groups = {}
    for name, (kind, detail) in failures.items():
        groups.setdefault((kind, detail), []).append(name)
    parts = []
    for (kind, detail), names in sorted(groups.items()):
        shown = ','.join(names[:4]) + (',+%d' % (len(names) - 4) if len(names) > 4 else '')
        parts.append('%s [%s] %s' % (kind, shown, detail))
    return '; '.join(parts)


@contextmanager
def progress_terminal():
    if sys.stdout.isatty():
        yield sys.stdout
        return
    try:
        terminal = open('/dev/tty', 'w', encoding='utf-8')
    except OSError:
        yield None
    else:
        with terminal:
            yield terminal


def failure_class(kind, detail):
    """What failures of one cause have in common: the kind and the
    diagnostic without its line, or the kind alone for wrong output. The
    token a diagnostic stops at is kept when it is punctuation, which tells
    constructs apart, and dropped when it is a name or a number."""
    if kind in ('MISMATCH', 'RUN-HANG', 'BUILD-HANG'):
        return kind
    text = re.sub(r'^\d+: ', '', detail)
    text = re.sub(r"near '(.*)'$", lambda m: m.group(0) if not re.search(r'\w', m.group(1))
                  else 'near …', text)
    parts = re.split(r'(DCC-[A-Z]\d+)', text)
    return ('%s %s' % (kind, ''.join(part if i % 2 else re.sub(r'\d+', 'N', part)
                                     for i, part in enumerate(parts))))[:110]


def fuzz(args, seeds, prefix=''):
    configs = select_configs(args.configs)
    counts = {}
    failing = []
    classes = {}
    total = len(seeds)
    progress = ''
    started = time.monotonic()

    def update_progress(completed):
        nonlocal progress
        filled = 24 * completed // total
        finish = 'ETA --:--:--'
        if completed:
            now = time.time()
            remaining = (time.monotonic() - started) * (total - completed) / completed
            finish_at = datetime.fromtimestamp(now + remaining)
            clock_format = '%H:%M:%S'
            if finish_at.date() != datetime.fromtimestamp(now).date():
                clock_format = '%Y-%m-%d ' + clock_format
            label = 'Finished' if completed == total else 'ETA'
            finish = '%s %s' % (label, finish_at.strftime(clock_format))
        progress = '\r%s[%-24s] %d/%d programs  %s\033[K' % (
            prefix, '#' * filled, completed, total, finish)
        print(progress, end='', file=terminal, flush=True)

    def report(message):
        nonlocal progress
        if progress:
            print('\r\033[K', end='', file=terminal, flush=True)
            if terminal is not sys.stdout:
                # tee may display this message after the next worker finishes.
                progress = ''
        print(message, flush=True)
        if progress:
            print(progress, end='', file=terminal, flush=True)

    with progress_terminal() as terminal, \
            concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
        show_progress = total > 0 and terminal is not None
        results = pool.map(lambda s: run_seed(s, args, configs), seeds)
        if show_progress:
            update_progress(0)
        for completed, (seed, status, failures) in enumerate(results, 1):
            if show_progress and completed % 10 == 0 and completed < total:
                update_progress(completed)
            if status in ('INVALID', 'GENERATOR'):
                counts[status] = counts.get(status, 0) + 1
                if args.verbose or status == 'GENERATOR':
                    report('%sseed %d: %s %s' % (prefix, seed, status, failures['-'][1]))
                continue
            real = {k: v for k, v in failures.items() if v[0] not in ('STACK', 'TOOBIG')}
            if any(v[0] == 'TOOBIG' for v in failures.values()):
                # past 64K the assembler's location counter wraps, and the
                # larger builds of the same program fail in the linker instead
                real = {k: v for k, v in real.items() if v[0] != 'BUILD'}
            if not real:
                status = 'limit-only' if failures else 'ok'
                counts[status] = counts.get(status, 0) + 1
                continue
            counts['FAIL'] = counts.get('FAIL', 0) + 1
            failing.append(seed)
            for name in sorted({failure_class(*failure) for failure in real.values()}):
                classes.setdefault(name, []).append(seed)
            report('%sseed %d: %s' % (prefix, seed, summarize(real)))
        if show_progress:
            update_progress(total)
            print(file=terminal, flush=True)
    tally = ', '.join('%s %d' % kv for kv in sorted(counts.items()))
    print('%s%d programs: %s' % (prefix, total, tally), flush=True)
    if len(failing) > 1:
        # one line per cause, most seeds first: where to start triage
        for name, hit in sorted(classes.items(), key=lambda item: (-len(item[1]), item[0])):
            shown = ' '.join(map(str, hit[:6])) + (' …' if len(hit) > 6 else '')
            print('%s  %3d  %s  (seeds %s)' % (prefix, len(hit), name, shown), flush=True)
    return 1 if failing or counts.get('GENERATOR') else 0


def run_campaign(args, seeds):
    frontend_status = 0
    if args.gen != 'frontend' and seeds and args.frontend_off != frontend.FEATURES:
        # Preserve expression seeds and cap duplicate artifacts from a frontend bug.
        probes = copy.copy(args)
        probes.gen, probes.off = 'frontend', args.frontend_off
        probes.work = args.work / 'frontend'
        # one seed for each probe family the generator rotates through
        frontend_status = fuzz(probes, seeds[:len(frontend.BROAD_GENERATORS)],
                               prefix='frontend ')
    return max(frontend_status, fuzz(args, seeds))


# ------------------------------------------------------------------- reduce

def returns_value(prog, block):
    """block is the body of a function that returns a value."""
    return any(f.body is block and f.ret is not None for f in prog.funcs)


def referenced(prog):
    used = set()
    for slot in gen.expr_slots(prog):
        e = gen.slot_get(slot)
        if e.op in ('var', 'idx', 'pidx', 'aend', 'addrof', 'bytes') \
                or (e.op == 'sizeof' and isinstance(e.a, gen.Decl)):
            used.add(e.a)
        elif e.op == 'addr':
            used.add(e.a[0])
    for b in gen.all_blocks(prog):
        for s in b.stmts:
            if s.op == 'for' and s.a is not None:
                used.add(s.a)
    for f in prog.funcs:
        for args in f.inputs:
            for a in args:
                if a.op in ('var', 'idx', 'addrof'):
                    used.add(a.a)
                elif a.op == 'addr':
                    used.add(a.a[0])
    for g in prog.globals:
        # a pointer's static initialiser names the array it points into
        if g in used and isinstance(g.init, gen.E) and g.init.op == 'addr':
            used.add(g.init.a[0])
    return used


def parented_slots(prog):
    """[(slot, parent expression or None, child index)] in a stable order.
    Loop headers are left out: simplifying one usually makes the loop endless."""
    roots = []

    def block(b):
        for d in b.decls:
            if isinstance(d.init, gen.E):
                roots.append((d, 'init'))
        for s in b.stmts:
            if s.op == 'decl' and isinstance(s.a.init, gen.E):
                roots.append((s.a, 'init'))
            if s.op not in ('for', 'while', 'do'):
                roots.extend((s.e, i) for i, e in enumerate(s.e) if e is not None)
            for sub in s.b:
                if sub is not None:
                    block(sub)

    for f in prog.funcs:
        block(f.body)
    out = []
    stack = [(slot, None, 0) for slot in reversed(roots)]
    while stack:
        slot, parent, index = stack.pop()
        out.append((slot, parent, index))
        e = gen.slot_get(slot)
        for i in range(len(e.k) - 1, -1, -1):
            stack.append(((e.k, i), e, i))
    return out


def is_lvalue_slot(parent, index):
    if parent is None:
        return False
    if parent.op in ('asg', 'incdec') and index == 0:
        return True
    return parent.op in ('fld', 'deref') and index == 0


class Reducer:
    """Shrinks a failing program. Every pass is a list of candidate edits in
    program order; candidates are tried in parallel and the first that keeps
    the failure is applied."""

    def __init__(self, prog, cfg, want, args, work):
        self.prog, self.cfg, self.want, self.args, self.work = prog, cfg, want, args, work
        self.tests = 0
        self.pool = concurrent.futures.ThreadPoolExecutor(max_workers=args.reduce_jobs)
        # an edit may not turn this failure into one that is already logged
        self.shapes = gen.known_shapes(prog)

    def still_fails(self, cand, lane=0):
        """cand is defined on the host and dcc still fails the same way."""
        self.tests += 1
        work = self.work / ('try%d' % lane)
        work.mkdir(parents=True, exist_ok=True)
        src = work / 't.c'
        try:
            src.write_text(gen.render(cand))
        except Exception:
            return False
        expected = None
        if self.want[0] not in ('COMPILE', 'CRASH', 'BUILD', 'BUILD-HANG', 'VERIFY'):
            ok, _ = host_build(src, work / 't.host', ['-O1'], timeout=60)
            if not ok:
                return False
            code, expected, _ = host_exec(work / 't.host', 5)
            if code != 0:
                return False
        kind, detail, output = dcc_run(src, work / 'dcc', self.cfg, self.args)
        if kind == 'ok' and expected is None:
            return False
        kind, detail = judge(kind, detail, output, expected)
        if signature(kind, detail) != self.want:
            return False
        checked, _ = host_oracle(copy.deepcopy(cand), work / 'host', repair=False,
                                 strict=False, timeout=5)
        return checked is not None and (expected is None or checked == expected)

    def sweep(self, candidates):
        """candidates(prog) lists edits in program order; each returns False to
        decline. Edits that survive alone are applied together, last first so
        earlier positions stay valid, when the failure survives that too."""
        changed = False
        pos = 0
        while True:
            cands = candidates(self.prog)
            if pos >= len(cands):
                return changed
            batch = cands[pos:pos + self.args.reduce_jobs]

            def apply(edits):
                cand = copy.deepcopy(self.prog)
                try:
                    for mutate in edits:
                        if mutate(cand) is False:
                            return None
                    if gen.known_shapes(cand) - self.shapes:
                        return None
                except (IndexError, AttributeError, ValueError, KeyError, TypeError,
                        StopIteration):
                    return None
                return cand

            def evaluate(item):
                lane, mutate = item
                cand = apply([mutate])
                return cand if cand is not None and self.still_fails(cand, lane) else None

            results = list(self.pool.map(evaluate, enumerate(batch)))
            hits = [k for k, c in enumerate(results) if c is not None]
            if not hits:
                pos += len(batch)
                continue
            changed = True
            # apply as many of the surviving edits together as still fail
            n = len(hits)
            while n > 1:
                together = apply([batch[k] for k in reversed(hits[:n])])
                if together is not None and self.still_fails(together):
                    self.prog = together
                    break
                n //= 2
            else:
                self.prog = results[hits[0]]
            pos += hits[0]

    # ---- candidate lists

    @staticmethod
    def only_tests(prog):
        names = [f.name for f in prog.tests]
        if len(names) < 2:
            return []

        def only(keep):
            def mutate(p):
                p.funcs = [f for f in p.funcs if f.kind != 'test' or f.name == keep]
            return mutate
        return [only(n) for n in names]

    @staticmethod
    def fewer_tests(prog):
        out = []
        tests = prog.tests
        if len(tests) > 1:
            for f in tests:
                def drop(p, name=f.name):
                    p.funcs = [g for g in p.funcs if g.name != name]
                out.append(drop)
        for f in tests:
            if len(f.inputs) > 1:
                for i in range(len(f.inputs)):
                    def drop_input(p, name=f.name, i=i):
                        g = next(x for x in p.funcs if x.name == name)
                        if len(g.inputs) < 2:
                            return False
                        del g.inputs[i]
                    out.append(drop_input)
        return out

    @staticmethod
    def fewer_statements(prog):
        out = []
        for bi, b in enumerate(gen.all_blocks(prog)):
            keeps = sum(1 for s in b.stmts if s.op == 'ret' and returns_value(prog, b))
            if len(b.stmts) - keeps > 1:
                def clear(p, bi=bi):
                    blk = gen.all_blocks(p)[bi]
                    blk.stmts = [s for s in blk.stmts if s.op == 'ret' and returns_value(p, blk)]
                out.append(clear)
            for si, s in enumerate(b.stmts):
                if s.op == 'ret' and returns_value(prog, b):
                    continue    # a non-void function must still end in its return

                def drop(p, bi=bi, si=si):
                    del gen.all_blocks(p)[bi].stmts[si]
                out.append(drop)
        return out

    @staticmethod
    def flatter(prog):
        """Replace a compound statement by one of its blocks. A block that
        jumps is only lifted to the end of its parent, so the edit never
        leaves unreachable code behind it."""
        out = []
        for bi, b in enumerate(gen.all_blocks(prog)):
            for si, s in enumerate(b.stmts):
                for k, sub in enumerate(s.b):
                    if sub is None:
                        continue
                    if s.op == 'block' and sub.decls:
                        continue
                    jumps = any(x.op in ('ret', 'break', 'continue') for x in sub.stmts)
                    if jumps and si != len(b.stmts) - 1:
                        continue

                    def lift(p, bi=bi, si=si, k=k):
                        blk = gen.all_blocks(p)[bi]
                        inner = blk.stmts[si].b[k]
                        if inner.decls:
                            blk.stmts[si] = gen.S('block', b=[inner])
                        else:
                            blk.stmts[si:si + 1] = inner.stmts
                    out.append(lift)
        return out

    @staticmethod
    def simpler_expressions(prog):
        out = []
        for i, (slot, parent, index) in enumerate(parented_slots(prog)):
            node = gen.slot_get(slot)
            t = gen.ty(node)
            if not gen.is_scalar(t) or is_lvalue_slot(parent, index) or node.op == 'const':
                continue
            options = []
            # a cast is only ever dropped ('plain'): replacing it by a cast of
            # its operand would be the same program again
            if node.op not in ('idx', 'fld', 'pidx', 'deref', 'addr', 'cast'):
                for k, kid in enumerate(node.k):
                    if node.op in ('asg', 'incdec') and k == 0:
                        continue
                    if gen.is_scalar(gen.ty(kid)):
                        options.append(('kid', k))
            options += [('const', 1), ('const', 0)]
            if node.op == 'cast' or (node.op == 'asg' and node.a != '='):
                options.append(('plain', 0))
            for what, k in options:
                def mutate(p, i=i, what=what, k=k):
                    slot = parented_slots(p)[i][0]
                    node = gen.slot_get(slot)
                    t = gen.ty(node)
                    if what == 'kid':
                        new = node.k[k]
                        if gen.ty(new) is not t:
                            new = gen.E('cast', [new], t=t)
                    elif what == 'const':
                        new = gen.simple_const(k, t)
                    elif node.op == 'cast':
                        new = node.k[0]
                    else:
                        node.a = '='
                        return None
                    gen.slot_set(slot, new)
                out.append(mutate)
        return out

    @staticmethod
    def without_unused(prog):
        def mutate(p):
            used = referenced(p)
            n = 0
            for b in gen.all_blocks(p):
                keep = [d for d in b.decls if d in used]
                n += len(b.decls) - len(keep)
                b.decls = keep
            keep = [g for g in p.globals if g in used]
            n += len(p.globals) - len(keep)
            p.globals = keep
            called, tables = set(), set()
            for slot in gen.expr_slots(p):
                e = gen.slot_get(slot)
                if e.op == 'call':
                    called.add(e.a)
                elif e.op == 'tcall':
                    tables.add(e.a)
                    called.update(e.a.funcs)
            keep = [f for f in p.funcs if f.kind == 'test' or f in called]
            n += len(p.funcs) - len(keep) + len(p.tables) - len(tables)
            p.funcs = keep
            p.tables = [t for t in p.tables if t in tables]
            return None if n else False
        return [mutate]

    @staticmethod
    def fewer_params(prog):
        out = []
        used = referenced(prog)
        for f in prog.funcs:
            if f.kind in ('rec', 'tab'):
                continue    # the signature is fixed by its other uses
            for pi, param in enumerate(f.params):
                if param in used:
                    continue

                def drop(p, name=f.name, pi=pi):
                    g = next(x for x in p.funcs if x.name == name)
                    del g.params[pi]
                    for args in g.inputs:
                        del args[pi]
                    for slot in gen.expr_slots(p):
                        e = gen.slot_get(slot)
                        if e.op == 'call' and e.a is g:
                            del e.k[pi]
                out.append(drop)
        return out

    @staticmethod
    def plainer_decls(prog):
        """Initialize a local with a constant instead of an expression."""
        out = []
        for bi, b in enumerate(gen.all_blocks(prog)):
            for di, d in enumerate(b.decls):
                if isinstance(d.init, gen.E) and d.init.op != 'const' and gen.is_scalar(d.t):
                    def plain(p, bi=bi, di=di):
                        dd = gen.all_blocks(p)[bi].decls[di]
                        dd.init = gen.simple_const(1, dd.t)
                    out.append(plain)
        return out

    def run(self):
        if not self.still_fails(copy.deepcopy(self.prog)):
            return False
        passes = [self.only_tests, self.fewer_tests, self.fewer_statements, self.flatter,
                  self.without_unused, self.fewer_params, self.plainer_decls,
                  self.simpler_expressions, self.without_unused]
        for round_ in range(8):
            changed = False
            for p in passes:
                changed |= self.sweep(p)
                if self.args.verbose:
                    print('  round %d %s: %d lines, %d tests run' % (
                        round_, p.__name__, len(gen.render(self.prog).splitlines()), self.tests))
                    sys.stdout.flush()
            if not changed:
                break
        return True


def frontend_signature(kind, detail):
    if kind == 'MISMATCH' and detail.startswith('lines '):
        return kind, detail.split()[1]
    return signature(kind, detail)


def reduce_frontend(prog, cfg, failure, work, args):
    """Drop independent probes while preserving the first failing check."""
    want = frontend_signature(*failure)
    tests = 0
    for probe in prog.probes:
        if len(prog.probes) == 1:
            break
        cand = replace(prog, probes=tuple(p for p in prog.probes if p is not probe))
        trial = work / f'try{tests}'
        tests += 1
        expected, _ = host_oracle(cand, trial, strict=False)
        if expected is None:
            continue
        kind, detail, output = dcc_run(trial / 't.c', trial / 'dcc', cfg, args)
        if frontend_signature(*judge(kind, detail, output, expected)) == want:
            prog = cand
    return prog, tests


def reduce_seed(seed, cfg_name, args):
    cfg = CONFIGS[cfg_name]
    work = args.work / ('%s-reduce-%s' % (seed, cfg_name))
    shutil.rmtree(work, ignore_errors=True)
    work.mkdir(parents=True)
    prog = make_program(seed, args)
    expected, reason = host_oracle(prog, work / 'orig')
    if expected is None:
        return seed, cfg_name, None, 'program is not usable: %s' % reason
    kind, detail, output = dcc_run(work / 'orig' / 't.c', work / 'orig' / 'dcc', cfg, args)
    kind, detail = judge(kind, detail, output, expected)
    if kind == 'ok':
        return seed, cfg_name, None, 'does not fail under %s' % cfg_name
    known = ''
    if isinstance(prog, frontend.Program):
        final, tests = reduce_frontend(prog, cfg, (kind, detail), work, args)
    else:
        reducer = Reducer(prog, cfg, signature(kind, detail), args, work)
        if not reducer.run():
            return seed, cfg_name, None, 'failure is not stable'
        final, tests = copy.deepcopy(reducer.prog), reducer.tests
        if reducer.shapes:
            known = ' [already has: %s]' % ','.join(sorted(reducer.shapes))
    expected, reason = host_oracle(final, work / 'final', repair=False)
    if expected is None:
        return seed, cfg_name, None, 'reduced program is not usable: %s' % reason
    out = work / 'reduced.c'
    write_program(final, out, title=', seed %d reduced under %s' % (seed, cfg_name))
    (work / 'reduced.expected').write_text(expected)
    kind2, detail2, output = dcc_run(out, work / 'final' / 'dcc', cfg, args)
    (work / 'reduced.actual').write_text(output)
    kind2, detail2 = judge(kind2, detail2, output, expected)
    for sub in work.glob('try*'):
        shutil.rmtree(sub, ignore_errors=True)
    if isinstance(prog, frontend.Program) and (
            frontend_signature(kind2, detail2) != frontend_signature(kind, detail)):
        return seed, cfg_name, None, 'failure is not stable'
    return seed, cfg_name, out, '%s %s (%d lines, %d tests)%s' % (
        kind2, detail2, len(out.read_text().splitlines()), tests, known)


def parse_seeds(text):
    seeds = []
    for part in text.split(','):
        low, separator, high = part.partition('-')
        try:
            start = int(low)
            end = int(high) if separator else start
        except ValueError:
            raise ValueError('invalid seed or range %r' % part) from None
        if separator and end <= start:
            raise ValueError('seed range %r must end above its starting seed; '
                             'use a single seed for one run' % part)
        seeds.extend(range(start, end + 1))
    return seeds


def main():
    global gen
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--gen', default='int', choices=('int', 'float', 'frontend'),
                        help='program generator: integer, float, or preprocessing and parsing '
                             'probes (frontend)')
    parser.add_argument('--seeds', default='1-100', help='seeds to run, e.g. 1-100,250')
    parser.add_argument('--configs', default='default',
                        help='production, modes (production + debug and no-narrow builds), '
                             'default (production + no exact schedules), all, '
                             'or a comma-separated list of config names')
    parser.add_argument('--tests', type=int, default=6, help='test functions per program')
    parser.add_argument('--size', type=int, default=10, help='statements per test function')
    parser.add_argument('--depth', type=int, default=3, help='statement nesting depth')
    parser.add_argument('--off', default='',
                        help='comma-separated generator features to leave out; `known` '
                             'leaves out every form that hits a logged dcc bug, `extended` '
                             'every construct added to widen the search. Features: %s'
                             % ', '.join(sorted(gen.FEATURES | frontend.FEATURES)))
    parser.add_argument('--no-swarm', action='store_true',
                        help='put every extended construct that is not off in every '
                             'program; by default each program gets a random subset, so '
                             'one rejected construct does not fail them all')
    parser.add_argument('--jobs', type=int, default=os.cpu_count() or 1)
    parser.add_argument('--reduce-jobs', type=int, default=16,
                        help='candidate edits tried at once per reduction')
    parser.add_argument('--work', type=Path, default=None)
    parser.add_argument('--emulator', default='ntvcm')
    parser.add_argument('--stack', type=int, default=4096, help='target stack bytes')
    parser.add_argument('--timeout', type=int, default=20, help='seconds to run a program')
    parser.add_argument('--build-timeout', type=int, default=120)
    parser.add_argument('--keep', action='store_true', help='keep passing seeds too')
    parser.add_argument('--verbose', action='store_true')
    parser.add_argument('--list-configs', action='store_true')
    parser.add_argument('--generate', nargs=2, metavar=('SEED', 'C'),
                        help='write a validated program, any generated headers, and FILE.expected')
    parser.add_argument('--reduce', help='seeds whose failure to reduce')
    parser.add_argument('--config', default='nopeep', help='config to reduce under')
    args = parser.parse_args()
    if args.gen == 'float':
        import clang_oracle_float_gen
        gen = clang_oracle_float_gen
    if args.work is None:
        suffix = '' if args.gen == 'int' else '-' + args.gen
        args.work = REPO / 'build' / ('clang-oracle-fuzz' + suffix)
    args.off = frozenset(x for x in args.off.split(',') if x)
    features = frontend.FEATURES if args.gen == 'frontend' else gen.FEATURES | frontend.FEATURES
    if 'extended' in args.off:
        # the constructs added to widen the search; without them a seed
        # names the program it named before
        args.off = args.off - {'extended'} | frontend.EXTENDED
        if args.gen != 'frontend':
            args.off |= frozenset(gen.EXTENDED)
    if 'known' in args.off:
        args.off -= {'known'}
        if args.gen != 'frontend':
            args.off |= frozenset(gen.KNOWN_BUGS)
            if not args.list_configs:
                for cfg in select_configs(args.reduce and args.config or args.configs):
                    args.off |= frozenset(gen.MODE_BUGS.get(cfg.name, ()))
    unknown = args.off - features
    if unknown:
        parser.error('unknown feature: %s' % ', '.join(sorted(unknown)))
    args.frontend_off = args.off & frontend.FEATURES
    if args.gen != 'frontend':
        args.off -= frontend.FEATURES
    elif features <= args.off:
        parser.error('all frontend features are disabled')
    if args.list_configs:
        for c in CONFIGS.values():
            print('%-48s %s' % (c.name, ' '.join(
                ['%s=%s' % kv for kv in c.env.items()] + list(c.options))))
        return 0
    if shutil.which('clang') is None:
        parser.error('host Clang compiler not found on PATH. Install clang with '
                     'AddressSanitizer and UndefinedBehaviorSanitizer support and rerun.')
    if not args.generate:
        dccmake = REPO / 'dccmake'
        if shutil.which(str(dccmake)) is None:
            parser.error(f'dccmake is missing or not executable at {dccmake}. '
                         'Build the repository tools with python3 scripts/build-dcc.py.')
        emulator = shutil.which(args.emulator)
        if emulator is None:
            parser.error(f'emulator {args.emulator!r} is missing or not executable. '
                         'Add ntvcm to PATH or pass its path with --emulator.')
        args.emulator = os.path.abspath(emulator)
    if args.generate:
        seed, path = int(args.generate[0]), Path(args.generate[1])
        work = args.work / ('%d-generate' % seed)
        prog = make_program(seed, args)
        expected, reason = host_oracle(prog, work)
        if expected is None:
            print('seed %d is not usable: %s' % (seed, reason))
            return 1
        try:
            write_program(prog, path, title=', seed %d' % seed, export=True)
        except FileExistsError as exc:
            print(exc)
            return 1
        path.with_suffix('.expected').write_text(expected)
        shutil.rmtree(work, ignore_errors=True)
        return 0
    seed_option = '--reduce' if args.reduce is not None else '--seeds'
    try:
        seeds = parse_seeds(args.reduce if args.reduce is not None else args.seeds)
    except ValueError as exc:
        parser.error('%s: %s' % (seed_option, exc))
    if args.reduce is not None:
        outer = max(1, args.jobs // args.reduce_jobs)
        with concurrent.futures.ThreadPoolExecutor(max_workers=outer) as pool:
            for seed, cfg, path, note in pool.map(
                    lambda s: reduce_seed(s, args.config, args), seeds):
                print('seed %d %s: %s%s' % (seed, cfg, note, ' -> %s' % path if path else ''))
                sys.stdout.flush()
        return 0
    return run_campaign(args, seeds)


if __name__ == '__main__':
    sys.exit(main())
