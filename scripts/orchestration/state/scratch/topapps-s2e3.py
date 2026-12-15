import glob, os, re, subprocess, collections

ROOT = "/home/dave/dcc-wt/s2e3"
BASE = "/home/dave/dcc-wt/s2e3-base/dcc"
NEW = ROOT + "/dcc"
KEYS = ("M1.rewrite.pointer", "M1.rewrite_site.pointer")


def stats(cmd, path):
    env = dict(os.environ, DCC_BIND_STATS="1")
    env.pop("DCC_BIND_AUDIT", None)
    p = subprocess.run([cmd, "-stack", "4096", "-I", "tests", "-I", os.path.dirname(path), path, "-o", "/dev/null"],
                       cwd=ROOT, env=env, capture_output=True, text=True)
    tot = collections.Counter()
    for line in p.stderr.splitlines():
        if not line.startswith("; BIND-STATS"):
            continue
        for m in re.finditer(r"(\S+)=(\d+)", line):
            k, v = m.group(1), int(m.group(2))
            if k == "M1.rewrite.pointer":
                tot["rw"] += v
            elif k.startswith("M1.rewrite_site.pointer."):
                tot["site"] += v
    return tot


files = sorted(glob.glob(ROOT + "/tests/*.c") + glob.glob(ROOT + "/tests/*/*.c"))
files = [f for f in files if "/known-bugs/" not in f]
rows = []
tb = tn = 0
for f in files:
    b, n = stats(BASE, f), stats(NEW, f)
    tb += b["rw"]
    tn += n["rw"]
    if b["rw"] or n["rw"]:
        rows.append((b["rw"], n["rw"], b["site"], n["site"], os.path.relpath(f, ROOT)))
rows.sort(reverse=True)
print("files=%d total M1.rewrite.pointer base=%d new=%d" % (len(files), tb, tn))
print("apps with base rewrites=%d, with new rewrites=%d" % (sum(1 for r in rows if r[0]), sum(1 for r in rows if r[1])))
print("top 15 by base site count (rw base->new, site base->new):")
for r in sorted(rows, key=lambda r: -r[2])[:15]:
    print("  %-40s rw %4d -> %-4d site %4d -> %d" % (r[4], r[0], r[1], r[2], r[3]))
print("top 5 by new rewrite count:")
for r in sorted(rows, key=lambda r: -r[1])[:5]:
    print("  %-40s rw %4d -> %-4d" % (r[4], r[0], r[1]))
