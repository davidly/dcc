#!/usr/bin/env python3
"""perf_rows.py <repo> <base> [--head]: may the performance rows of a batch land?

Compares tests/perf_baselines.csv of the working tree (--head: of HEAD) with the merge-base of <base> and HEAD. A row may be
appended, and a row may change if none of its numbers rises. A row that is removed, a number that rises and a changed or
appended row with an empty number are rejected. gate.sh, remote-gate.sh, prove.py and verify-batch.py all use this test.
Exit 0 if every change is allowed. --selftest runs the unit tests.
"""
import csv
import subprocess
import sys

ROWS = 'tests/perf_baselines.csv'


def load(text):
    """CSV text -> {app: (fields...)}; the header counts as a row. A name given twice is an error."""
    rows = {}
    for row in csv.reader(text.splitlines()):
        if row and row[0] in rows:
            raise ValueError('%s: more than one row' % row[0])
        if row:
            rows[row[0]] = tuple(row[1:])
    return rows


def compare(old_text, new_text):
    """(errors, lowered apps, appended apps)."""
    try:
        old, new = load(old_text), load(new_text)
    except ValueError as error:
        return [str(error)], [], []
    errors = ['%s: row removed' % app for app in old if app not in new]
    lowered, added = [], []
    for app, numbers in new.items():
        before = old.get(app)
        if numbers == before:
            continue
        if len(numbers) != 4 or not all(n.isdigit() for n in numbers):
            errors.append('%s: empty or bad number: %s' % (app, ','.join(numbers)))
        elif before is None:
            added.append(app)
        elif any(b.isdigit() and int(n) > int(b) for b, n in zip(before, numbers)):
            errors.append('%s: number rises: %s -> %s' % (app, ','.join(before), ','.join(numbers)))
        else:
            lowered.append(app)
    return errors, lowered, added


def check(repo, base, head=False):
    """(errors, summary) for the batch in repo."""
    def git(*args):
        return subprocess.run(['git', '-C', repo, *args], capture_output=True, text=True, check=True).stdout

    old = git('show', '%s:%s' % (git('merge-base', base, 'HEAD').strip(), ROWS))
    if head:
        new = git('show', 'HEAD:' + ROWS)
    else:
        with open('%s/%s' % (repo, ROWS)) as handle:
            new = handle.read()
    errors, lowered, added = compare(old, new)
    parts = ['%d row(s) lowered' % len(lowered) + (': ' + ' '.join(lowered) if lowered else ''),
             '%d appended' % len(added) + (': ' + ' '.join(added) if added else '')]
    return errors, ', '.join(parts)


def selftest():
    head = 'app,a,b,c,d\n'
    old = head + '"x","10","20","30","40"\n"y","1","2","3","4"\n'
    y = '"y","1","2","3","4"\n'
    cases = [
        ('unchanged', old, (0, [], [])),
        ('lowered', head + '"x","9","20","30","40"\n' + y, (0, ['x'], [])),
        ('raised', head + '"x","10","20","31","40"\n' + y, (1, [], [])),
        ('one lower, one higher', head + '"x","9","20","30","41"\n' + y, (1, [], [])),
        ('removed', head + y, (1, [], [])),
        ('renamed', head + '"z","10","20","30","40"\n' + y, (1, [], ['z'])),
        ('empty number', head + '"x","10","","30","40"\n' + y, (1, [], [])),
        ('missing number', head + '"x","10","20","30"\n' + y, (1, [], [])),
        ('appended', old + '"z","1","1","1","1"\n', (0, [], ['z'])),
        ('appended with an empty number', old + '"z","1","","1","1"\n', (1, [], [])),
        ('row given twice', old + y, (1, [], [])),
        ('header changed', old.replace('app,a', 'app,q'), (1, [], [])),
        ('quotes only', old.replace('"', ''), (0, [], [])),
    ]
    bad = 0
    for name, new, want in cases:
        errors, lowered, added = compare(old, new)
        if (len(errors), lowered, added) != want:
            bad += 1
            print('FAIL %s: %s' % (name, (errors, lowered, added)))
    print('selftest: %d case(s), %d failed' % (len(cases), bad))
    return bad != 0


def main():
    args = [a for a in sys.argv[1:] if a != '--head']
    if args == ['--selftest']:
        return selftest()
    if len(args) != 2:
        print(__doc__)
        return 2
    errors, summary = check(args[0], args[1], '--head' in sys.argv)
    for error in errors:
        print(error)
    print(summary)
    return errors != []


if __name__ == '__main__':
    sys.exit(main())
