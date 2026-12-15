#!/usr/bin/env python3
"""split1.py SRC OUTDIR PREFIX : one program per statement line between 'int s = 0;' and 'return s + sink;'."""
import sys
from pathlib import Path

src = Path(sys.argv[1]).read_text().split("\n")
out = Path(sys.argv[2])
pre = sys.argv[3]
out.mkdir(parents=True, exist_ok=True)
a = next(i for i, l in enumerate(src) if l.strip() == "int s = 0;")
b = next(i for i, l in enumerate(src) if l.strip() == "return s + sink;")
for k, i in enumerate(range(a + 1, b)):
    lines = src[:a + 1] + [src[i]] + src[b:]
    (out / ("%s%03d.c" % (pre, k))).write_text("\n".join(lines) + "\n")
