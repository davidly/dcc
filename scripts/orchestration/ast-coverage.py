#!/usr/bin/env python3
"""AST-builder coverage report: how much late-binding repair work is left.

  ast-coverage.py [--out DIR] [--task-prefix cov] [--reuse] [--fuzzsplit-args '...'] LABEL=WORKTREE ...
  ast-coverage.py --selftest

Question: what share of the late-binding repairs (the work the AST build should do) still happens after parsing,
compared with a baseline? The first LABEL=WORKTREE is the baseline; the others are compared with it. Every worktree
must be built and carry the same corpus (overlay the same tests/ and scripts/clang-oracle-fuzz.py on older trees and
copy the tests/extended-tests submodule contents into each). The report measures only the compiles every tree produced.

For each tree it runs `fuzzsplit.py <worktree> <task> CENSUS` (sharded scripts/bind-stats.py over every idle host),
merges the shard counters into DIR/raw-<label>.json and then writes DIR/ast-coverage.md and DIR/ast-coverage.json.
--reuse skips the census of a label whose raw file already exists. DIR defaults to $DCC_ORCH_HOME/reports/ast-coverage.

Metrics, over the counter keys the baseline tree knows (keys added later count new machinery, not repairs):
  repair events   total of those counters; the fall in this number is the share of repair work the AST build displaced.
                  A* keys count every expression rebuild, so event totals overstate applications; "apps" (compiles
                  touched) is the steadier measure and is reported too.
  repair-free     compiles (corpus file x configuration) in which none of those counters fired: fully bound at build.
The BOOKKEEPING counters are left out of all of these and are listed in a section of their own.
"""

import argparse
import glob
import importlib.util
import json
import os
import pathlib
import re
import subprocess
import sys
import tempfile
from collections import defaultdict

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import fuzzsplit as fz  # noqa: E402


# Counters of work that repairs nothing: M1.alias_noted fills the alias list the exact kernels hash, and
# M1.alias_rewrite replaces the `#d<id>` placeholder of an already bound declaration by its internal name.
BOOKKEEPING = ('M1.alias_noted', 'M1.alias_rewrite')


def load_bind_stats():
    spec = importlib.util.spec_from_file_location('bind_stats', os.path.join(ROOT, 'scripts', 'bind-stats.py'))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def family(key):
    return re.match(r'[A-Z]+', key).group(0)


def pct(now, base):
    return 100.0 * (now - base) / base if base else 0.0


def flatten(raw, keys):
    """Per-key events and apps, plus repair-free compile counts per corpus group."""
    events = defaultdict(int)
    apps = defaultdict(int)
    free = defaultdict(lambda: [0, 0])
    for cell, per_app in raw['per_cell'].items():
        group = cell.split('|', 1)[0]
        for stats in per_app.values():
            hit = False
            for key, count in stats.items():
                if count > 0 and key in keys:
                    events[key] += count
                    apps[key] += 1
                    hit = True
            free[group][1] += 1
            if not hit:
                free[group][0] += 1
    return events, apps, free


def restrict(raws):
    """Keep only the compiles (cell and app) every tree produced, so each tree is measured on the same corpus."""
    shared = None
    for raw in raws.values():
        present = {(cell, app) for cell, per_app in raw['per_cell'].items() for app in per_app}
        shared = present if shared is None else shared & present
    kept, excluded, dropped = {}, {}, set()
    for label, raw in raws.items():
        per_cell, total = {}, 0
        for cell, per_app in raw['per_cell'].items():
            sub = {app: stats for app, stats in per_app.items() if (cell, app) in shared}
            total += len(per_app)
            if sub:
                per_cell[cell] = sub
        kept[label] = dict(raw, per_cell=per_cell)
        excluded[label] = total - len(shared)
        dropped |= {cell.split('|', 1)[0] for cell in raw['per_cell']} - {cell.split('|', 1)[0] for cell in per_cell}
    return kept, {'common': len(shared), 'excluded': excluded, 'dropped_groups': sorted(dropped)}


def analyze(raws, order):
    raws, corpus = restrict(raws)
    base = raws[order[0]]
    keys = set(base.get('keys', []))
    for per_app in base['per_cell'].values():
        for stats in per_app.values():
            keys.update(k for k, c in stats.items() if c > 0)
    out = {'baseline': order[0], 'labels': {}, 'keys': len(keys - set(BOOKKEEPING)), 'corpus': corpus}
    for label in order:
        events, apps, free = flatten(raws[label], keys - set(BOOKKEEPING))
        kept_events, kept_apps, _ = flatten(raws[label], set(BOOKKEEPING))
        fams = defaultdict(lambda: {'events': 0, 'apps': 0})
        for key in events:
            fams[family(key)]['events'] += events[key]
            fams[family(key)]['apps'] += apps[key]
        total_free = sum(g[0] for g in free.values())
        total = sum(g[1] for g in free.values())
        out['labels'][label] = {
            'events': sum(events.values()), 'apps': sum(apps.values()), 'by_key': dict(events), 'apps_by_key': dict(apps),
            'by_family': dict(fams), 'free': {g: list(v) for g, v in free.items()},
            'free_total': total_free, 'compiles': total, 'failures': len(raws[label].get('failures', [])),
            'bookkeeping': {key: [kept_events[key], kept_apps[key]] for key in BOOKKEEPING},
            'rev': raws[label].get('rev'), 'subject': raws[label].get('subject', ''),
        }
    return out


def movement(base_events, events):
    bins = [('zero events now', 0), ('down 90% or more', 0), ('down 50-90%', 0), ('down 10-50%', 0),
            ('within 10%', 0), ('up more than 10%', 0)]
    counts = dict(bins)
    for key, was in base_events.items():
        if was <= 0:
            continue
        now = events.get(key, 0)
        change = pct(now, was)
        if now == 0:
            counts['zero events now'] += 1
        elif change <= -90:
            counts['down 90% or more'] += 1
        elif change <= -50:
            counts['down 50-90%'] += 1
        elif change <= -10:
            counts['down 10-50%'] += 1
        elif change < 10:
            counts['within 10%'] += 1
        else:
            counts['up more than 10%'] += 1
    return counts


def render(result, order):
    base_label, last = order[0], order[-1]
    labels = result['labels']
    base, now = labels[base_label], labels[last]
    lines = ['# AST-builder coverage: late-binding repairs after parsing', '']
    lines.append('Baseline `%s`; compared: %s. %d counter keys known to the baseline.' % (
        base_label, ', '.join('`%s`' % l for l in order[1:]), result['keys']))
    corpus = result['corpus']
    lines.append('Corpus: the %d compiles (file x configuration) that every tree produced; excluded because a tree failed '
                 'to compile them or lacked them: %s.' % (
                     corpus['common'], ', '.join('%s %d' % (l, corpus['excluded'][l]) for l in order)))
    if corpus['dropped_groups']:
        lines.append('Groups missing from at least one tree and left out entirely: %s (populate them in every tree to include them).' %
                     ', '.join(corpus['dropped_groups']))
    lines.append('')
    lines.append('## Headline')
    lines.append('')
    lines.append('* Repair events: **%.0f%% fewer** than the baseline (%d -> %d). Repairs still applied: %.0f%% of the baseline.' % (
        -pct(now['events'], base['events']), base['events'], now['events'], 100.0 * now['events'] / max(1, base['events'])))
    lines.append('* Compiles touched by repairs (apps): %.0f%% fewer (%d -> %d).' % (
        -pct(now['apps'], base['apps']), base['apps'], now['apps']))
    lines.append('* Repair-free compiles (fully bound at AST build): %.1f%% now, %.1f%% at the baseline.' % (
        100.0 * now['free_total'] / max(1, now['compiles']), 100.0 * base['free_total'] / max(1, base['compiles'])))
    lines.append('')
    header = '| | ' + ' | '.join(order) + ' |'
    rule = '|---|' + '---:|' * len(order)
    lines += ['## Trees', '', header, rule]
    lines.append('| revision | ' + ' | '.join('%s' % (labels[l]['subject'] or labels[l]['rev'] or '') for l in order) + ' |')
    lines.append('| repair events | ' + ' | '.join('%d' % labels[l]['events'] for l in order) + ' |')
    lines.append('| change vs baseline | ' + ' | '.join('%+.0f%%' % pct(labels[l]['events'], base['events']) for l in order) + ' |')
    lines.append('| apps (compiles touched, summed over keys) | ' + ' | '.join('%d' % labels[l]['apps'] for l in order) + ' |')
    lines.append('| repair-free compiles | ' + ' | '.join(
        '%d / %d (%.1f%%)' % (labels[l]['free_total'], labels[l]['compiles'], 100.0 * labels[l]['free_total'] / max(1, labels[l]['compiles']))
        for l in order) + ' |')
    lines.append('| compile failures (whole census) | ' + ' | '.join('%d' % labels[l]['failures'] for l in order) + ' |')
    lines.append('')
    lines += ['## By repair family (events)', '', header, rule]
    for fam in sorted({f for l in order for f in labels[l]['by_family']}):
        cells = []
        for l in order:
            entry = labels[l]['by_family'].get(fam, {'events': 0})
            cells.append('%d (%+.0f%%)' % (entry['events'], pct(entry['events'], base['by_family'].get(fam, {'events': 0})['events']))
                         if base['by_family'].get(fam, {'events': 0})['events'] else '%d' % entry['events'])
        lines.append('| %s | %s |' % (fam, ' | '.join(cells)))
    lines.append('')
    lines += ['## Repair-free compiles by corpus group', '', header, rule]
    for group in sorted({g for l in order for g in labels[l]['free']}):
        cells = []
        for l in order:
            free, total = labels[l]['free'].get(group, [0, 0])
            cells.append('%d / %d (%.1f%%)' % (free, total, 100.0 * free / max(1, total)))
        lines.append('| %s | %s |' % (group, ' | '.join(cells)))
    lines.append('')
    lines += ['## Movement of the baseline keys (%s vs %s)' % (last, base_label), '', '| keys | count |', '|---|---:|']
    for name, count in movement(base['by_key'], now['by_key']).items():
        lines.append('| %s | %d |' % (name, count))
    lines.append('')
    lines += ['## Largest repairs still applied (%s)' % last, '',
              '| key | events now | baseline | change | compiles touched |', '|---|---:|---:|---:|---:|']
    ranked = sorted(now['by_key'].items(), key=lambda kv: -kv[1])[:15]
    for key, events in ranked:
        was = base['by_key'].get(key, 0)
        lines.append('| `%s` | %d | %d | %s | %d |' % (
            key, events, was, '%+.0f%%' % pct(events, was) if was else 'new', now['apps_by_key'].get(key, 0)))
    lines.append('')
    lines += ['## Bookkeeping (not repairs, in none of the numbers above): events / compiles touched', '', header, rule]
    for key in BOOKKEEPING:
        lines.append('| `%s` | %s |' % (key, ' | '.join('%d / %d' % tuple(labels[l]['bookkeeping'][key]) for l in order)))
    lines.append('')
    lines += ['## How to read this', '',
              '* The numbers count late-binding repairs that still fire after parsing (`scripts/bind-stats.py`, DCC_BIND_STATS), '
              'not source constructs. The share the AST build now handles is the fall in repair events and in compiles touched.',
              '* Only counter keys the baseline knows are counted, so counters added later for new machinery do not hide progress.',
              '* A* counters count every expression rebuild, so event totals overstate applications; use the apps rows for '
              'the steadier view. Repair-free compiles is the strictest measure: one repair anywhere in a compile removes it.',
              '* Deleting a repair is only safe once its counter is zero on the census and on every fuzz window.', '']
    return '\n'.join(lines)


def run_census(label, worktree, task, out, extra, bs):
    if not os.path.exists(os.path.join(worktree, 'dcc')):
        sys.exit('%s: %s has no built dcc (python3 scripts/build-dcc.py --skip-debug-host --jobs 4)' % (label, worktree))
    shard_glob = os.path.join(worktree, 'build', 'fuzzsplit', '%s-*-CENSUS.json' % task)
    for stale in glob.glob(shard_glob):
        os.remove(stale)
    log = os.path.join(out, 'census-%s.log' % label)
    cmd = [sys.executable, os.path.join(HERE, 'fuzzsplit.py'), worktree, task, 'CENSUS'] + extra
    print('census %s: %s' % (label, ' '.join(cmd)), flush=True)
    with open(log, 'w') as handle:
        rc = subprocess.run(cmd, stdout=handle, stderr=subprocess.STDOUT).returncode
    with open(log) as handle:
        print(''.join(handle.readlines()[-4:]), end='', flush=True)
    shards = sorted(glob.glob(shard_glob))
    if rc or not shards:
        sys.exit('%s: census failed (rc=%d, %d shards); see %s' % (label, rc, len(shards), log))
    raw = bs.merge_raw(shards)
    raw['keys'] = bs.known_keys(pathlib.Path(worktree) / 'src' / 'dcc')
    raw['subject'] = subprocess.run(['git', '-C', worktree, 'log', '-1', '--format=%h %s'], capture_output=True, text=True).stdout.strip()
    return raw


def selftest():
    def raw(per_app, keys, failures=0):
        return {'rev': 'x', 'subject': 's', 'keys': keys, 'failures': ['f'] * failures, 'compiles': len(per_app),
                'per_cell': {'tests|default': per_app}}
    base = raw({'a.c': {'A1.x': 10, 'M1.y': 4}, 'b.c': {'A1.x': 6, 'M1.alias_noted': 5}, 'c.c': {'D.z': 2}},
               ['A1.x', 'M1.y', 'M1.alias_noted', 'D.z'])
    now = raw({'a.c': {'A1.x': 2, 'N9.new': 50}, 'b.c': {'M1.alias_noted': 7}, 'c.c': {'D.z': 2}, 'only-now.c': {'A1.x': 99}},
              ['A1.x', 'M1.y', 'D.z', 'N9.new'])
    result = analyze({'base': base, 'now': now}, ['base', 'now'])
    assert result['corpus']['common'] == 3 and result['corpus']['excluded'] == {'base': 0, 'now': 1}, result['corpus']
    b, n = result['labels']['base'], result['labels']['now']
    assert (b['events'], n['events']) == (22, 4), (b['events'], n['events'])
    assert (b['free_total'], n['free_total']) == (0, 1), (b['free_total'], n['free_total'])
    assert n['by_family']['A']['events'] == 2 and 'N' not in n['by_family']
    moved = movement(b['by_key'], n['by_key'])
    assert moved['zero events now'] == 1 and moved['down 50-90%'] == 1 and moved['within 10%'] == 1, moved
    assert sum(moved.values()) == 3, moved
    text = render(result, ['base', 'now'])
    assert b['bookkeeping']['M1.alias_noted'] == [5, 1] and n['bookkeeping']['M1.alias_noted'] == [7, 1], n['bookkeeping']
    assert result['keys'] == 3 and '| `M1.alias_noted` | 5 / 1 | 7 / 1 |' in text, text
    assert '**82% fewer**' in text and '33.3% now' in text, text
    with tempfile.TemporaryDirectory() as tmp:
        path = os.path.join(tmp, 'raw-base.json')
        with open(path, 'w') as handle:
            json.dump(base, handle)
        assert json.load(open(path))['keys'] == base['keys']
    print('selftest: ok')
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('trees', nargs='*', metavar='LABEL=WORKTREE', help='first is the baseline')
    parser.add_argument('--out', default=os.path.join(fz.HOME, 'reports', 'ast-coverage'))
    parser.add_argument('--task-prefix', default='cov')
    parser.add_argument('--reuse', action='store_true', help='use an existing raw-<label>.json instead of a new census')
    parser.add_argument('--fuzzsplit-args', default='', help='extra arguments for fuzzsplit.py (for example --hosts local)')
    parser.add_argument('--selftest', action='store_true')
    args = parser.parse_args()
    if args.selftest:
        return selftest()
    if len(args.trees) < 2 or any('=' not in t for t in args.trees):
        parser.error('need a baseline and at least one tree as LABEL=WORKTREE')
    os.makedirs(args.out, exist_ok=True)
    bs = load_bind_stats()
    order, raws = [], {}
    for spec in args.trees:
        label, _, worktree = spec.partition('=')
        raw_path = os.path.join(args.out, 'raw-%s.json' % label)
        if args.reuse and os.path.exists(raw_path):
            raw = json.load(open(raw_path))
        else:
            raw = run_census(label, os.path.abspath(worktree), '%s-%s' % (args.task_prefix, label), args.out,
                             args.fuzzsplit_args.split(), bs)
            with open(raw_path, 'w') as handle:
                json.dump(raw, handle)
        order.append(label)
        raws[label] = raw
    result = analyze(raws, order)
    with open(os.path.join(args.out, 'ast-coverage.json'), 'w') as handle:
        json.dump({k: v for k, v in result.items()}, handle, indent=1, sort_keys=True)
    text = render(result, order)
    report = os.path.join(args.out, 'ast-coverage.md')
    with open(report, 'w') as handle:
        handle.write(text)
    print(text)
    print('wrote %s' % report)
    return 0


if __name__ == '__main__':
    sys.exit(main())
