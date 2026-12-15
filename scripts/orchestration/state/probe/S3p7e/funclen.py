#!/usr/bin/env python3
"""funclen.py <file.c>... -- name...: line count of each named function definition (start line to closing '}')."""
import re
import sys

i = sys.argv.index("--")
files, names = sys.argv[1:i], sys.argv[i + 1:]
for path in files:
    lines = open(path, errors="replace").read().split("\n")
    for name in names:
        pat = re.compile(r"^[a-zA-Z].*\b%s\s*\(" % re.escape(name))
        for k, line in enumerate(lines):
            if pat.match(line) and not line.rstrip().endswith(";"):
                j = k
                while j < len(lines) and lines[j] != "}":
                    j += 1
                print("%-44s %5d  %s:%d" % (name, j - k + 1, path.split("/")[-1], k + 1))
                break
