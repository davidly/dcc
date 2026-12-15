#!/usr/bin/env python3
"""gen_len.py: static names of every length 1..70 at nested depth: what the parent accepts, how M1 classifies the alias.
Writes probe/S2e7/w/len/len_NN.c and prints one row per length (parent rc, first diagnostic, cur counters)."""
import os, re, subprocess, sys

ROOT = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(ROOT, "w", "len")
PARENT = "/home/dave/dcc-wt/s2e7-base"
CUR = os.environ.get("CUR", "/home/dave/dcc-wt/s2e7")
os.makedirs(OUT, exist_ok=True)

TEMPLATE = """int g(int k)
{
    int r = 0;
    int %(n)s = 100;
    {
        static int %(n)s = 3;
        if (k)
            r += %(n)s;
        else
            r -= %(n)s;
        %(n)s += k;
        for (int j = 0; j < k; j++)
            r += %(n)s;
        {
            int %(n)s = 7;
            r += %(n)s;
        }
        r += %(n)s;
    }
    {
        static char %(n)s = 9;
        r += %(n)s;
        if (r > 3)
            r += %(n)s;
    }
    r += %(n)s;
    return r;
}
int main(void) { return g(1) + g(2); }
"""


def comp(root, path, stats):
    env = dict(os.environ)
    env.pop("DCC_BIND_STATS", None)
    if stats:
        env["DCC_BIND_STATS"] = "1"
    p = subprocess.run([os.path.join(root, "dcc"), "-I" + root, path, "-o", path[:-2] + (".c.mac" if not stats else ".s.mac")],
                       env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=120)
    return p


def counters(err):
    d = {}
    for line in err.decode().splitlines():
        if not line.startswith("; BIND-STATS"):
            continue
        for tok in line.split():
            m = re.match(r"^((?:S2e7|M1)\.[A-Za-z0-9_.]+)=(\d+)$", tok)
            if m:
                d[m.group(1)] = d.get(m.group(1), 0) + int(m.group(2))
    return d


def main():
    lengths = [int(a) for a in sys.argv[1:]] or list(range(1, 71))
    for L in lengths:
        n = "v" + "x" * (L - 1)
        path = os.path.join(OUT, "len_%02d.c" % L)
        with open(path, "w") as f:
            f.write(TEMPLATE % {"n": n})
        p = comp(PARENT, path, False)
        err = p.stderr.decode().strip().splitlines()
        first = err[0][:90] if err else ""
        c = comp(CUR, path, True)
        k = counters(c.stderr)
        row = [L, p.returncode, c.returncode, first,
               "pub=%d link=%d unl=%d nun=%d mis=%d noted_static=%d rew_static=%d top=%d" % (
                   k.get("S2e7.static_published", 0), k.get("S2e7.static_linked", 0),
                   k.get("S2e7.static_unlinked", 0), k.get("S2e7.static_note_unpublished", 0),
                   k.get("S2e7.static_link_name_mismatch", 0), k.get("M1.alias_noted.static", 0),
                   k.get("M1.rewrite.static", 0), k.get("S2e7.static_top_level", 0)),
               "noted=%d rew=%d" % (k.get("M1.alias_noted", 0), k.get("M1.rewrite", 0))]
        print(*row, sep=" | ")
        for ext in (".c.mac", ".s.mac"):
            q = path[:-2] + ext
            if os.path.exists(q):
                os.unlink(q)


main()
