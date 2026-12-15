#!/usr/bin/env python3
"""Small throwaway generator of tag/block-shape programs for the S2c2a always-on bind check.
taggen.py <new-dcc> <base-dcc> <count> <workdir> : compiles each program with both compilers (env unset and DCC_BIND_AUDIT=1,
modes plain/-g/-gline), reports internal errors, bind audit failures and any .mac difference."""
import os, random, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

new, base, count, work = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4]
os.makedirs(work, exist_ok=True)
TAGS = ["Fa", "Fb", "Fc"]
UTAGS = ["Ua", "Ub"]


def tag(r):
    return r.choice(["struct ", "union "]) + r.choice(TAGS + UTAGS)


def stmt(r, depth, names):
    k = r.randint(0, 17)
    n = "v%d" % r.randint(0, 3)
    if k == 0:
        return "%s *%s = 0; r += %s == 0;" % (tag(r), n, n)
    if k == 1:
        return "int %s = %d; r += %s;" % (n, r.randint(0, 9), n)
    if k == 2:
        return "{ %s }" % block(r, depth + 1, names)
    if k == 3:
        return "for (int %s = 0; %s < 2; %s++) { %s }" % (n, n, n, block(r, depth + 1, names))
    if k == 4:
        return "for (%s *%s = 0; r < 3; r++) { %s }" % (tag(r), n, block(r, depth + 1, names))
    if k == 5:
        return "switch (r & 1) { case 0: { %s } break; default: { %s } }" % (
            block(r, depth + 1, names), block(r, depth + 1, names))
    if k == 6:
        return "r += (int)sizeof(%s *);" % tag(r)
    if k == 7:
        return "{ struct Fd { int a; char b; } o; struct Fd *p = &o; o.a = %d; r += p->a; }" % r.randint(1, 5)
    if k == 8:
        return "{ typedef struct { char a[%d]; } An; An z; r += (int)sizeof(z); }" % r.randint(1, 4)
    if k == 9:
        return "while (r < 2) { int %s = r; r += %s + 1; { int %s = 2; r += %s; } }" % (n, n, n, n)
    if k == 10:
        return "{ enum E%d { A%d, B%d = 5 } e = B%d; r += e; }" % ((r.randint(0, 3),) * 4)
    if k == 11:
        return "{ static int %s = %d; %s += 1; r += %s; }" % (n, r.randint(0, 5), n, n)
    if k == 12:
        return "{ int %s[%d]; %s[0] = r; r += %s[0]; }" % (n, r.randint(1, 4), n, n)
    if k == 13:
        return "{ register int %s; for (%s = 0; %s < 3; %s++) r += %s; }" % ((n,) * 5)
    if k == 14:
        return "if (r > 100) { int %s = 1; r += %s; goto L; }" % (n, n)
    if k == 15:
        return "{ const int %s = %d; int w = %s; r += w; }" % (n, r.randint(0, 5), n)
    if k == 16:
        return "r += inl(%d);" % r.randint(0, 3)
    return "{ int %s = r; { int %s = %s + 1; r += %s; } r += %s; }" % (n, n, n, n, n)


def block(r, depth, names):
    if depth > 3:
        return "r++;"
    return " ".join(stmt(r, depth, names) for _ in range(r.randint(1, 3)))


def program(seed):
    r = random.Random(seed)
    pre = ""
    if r.random() < 0.3:
        pre += "struct Fa { int a; };\n"
    if r.random() < 0.2:
        pre += "union Ua { int i; char c; };\n"
    pre += "static inline int inl(int a) { int t[2]; t[0] = a; { int u = a + 1; t[1] = u; } return t[0] + t[1]; }\n"
    body = " ".join(stmt(r, 0, []) for _ in range(r.randint(2, 5)))
    dead = ""
    if r.random() < 0.3:
        dead = "return r; { int dd = 1; r += dd; L: r++; }" if r.random() < 0.5 else "return r; { int dd = 1; r += dd; }"
    else:
        dead = "L: ;"
    return pre + "int main(void){ int r = 0; %s %s return r; }\n" % (body, dead)


def comp(c, f, opt, audit):
    env = dict(os.environ)
    env.pop("DCC_BIND_AUDIT", None)
    if audit:
        env["DCC_BIND_AUDIT"] = "1"
    out = f + ".%s.%s.mac" % (os.path.basename(os.path.dirname(c)), opt.replace("-", "") or "p")
    p = subprocess.run([c, f, "-o", out, *([opt] if opt else [])], env=env, stdout=subprocess.PIPE,
                       stderr=subprocess.PIPE, text=True, timeout=60)
    mac = open(out, errors="replace").read().split("\n", 1)[-1] if os.path.exists(out) else ""
    if os.path.exists(out):
        os.remove(out)
    return p.returncode, p.stderr.replace(f, "F"), mac


def one(seed):
    f = os.path.join(work, "p%d.c" % seed)
    open(f, "w").write(program(seed))
    bad = []
    for opt in ("", "-g", "-gline"):
        for audit in (False, True):
            a = comp(new, f, opt, audit)
            b = comp(base, f, opt, audit)
            if "internal error" in a[1] or "bind audit" in a[1]:
                bad.append("%d %s audit=%d ERR %s" % (seed, opt, audit, a[1].splitlines()[0] if a[1] else ""))
            elif a != b:
                bad.append("%d %s audit=%d DIFF rc %d/%d" % (seed, opt, audit, a[0], b[0]))
    if not bad:
        os.remove(f)
    return seed, bad, a[0]


fails = rc_err = 0
with ThreadPoolExecutor(8) as ex:
    for seed, bad, rc in ex.map(one, range(count)):
        rc_err += rc != 0
        for b in bad:
            fails += 1
            print(b)
print("programs=%d fails=%d nonzero_rc=%d" % (count, fails, rc_err))
