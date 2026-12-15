"""Sum DCC_BIND_STATS counters (matching a regex) over files. usage: sumstats.py [--audit] REGEX files..."""
import os, re, subprocess, sys, collections
from concurrent.futures import ThreadPoolExecutor

args = sys.argv[1:]
audit = False
if args[0] == "--audit":
    audit = True
    args = args[1:]
pat = re.compile(args[0])
files = args[1:]
DCC = "/home/dave/dcc-wt/s2e4/dcc"
WORK = "/home/dave/dcc-plan/probe/S2e4/cmpwork"
env = dict(os.environ, DCC_BIND_STATS="1")
if audit:
    env["DCC_BIND_AUDIT"] = "1"


def run(item):
    idx, f = item
    tot = collections.Counter()
    for flags in ((), ("-fno-narrow",)):
        out = os.path.join(WORK, "ss%d.mac" % idx)
        p = subprocess.run([DCC, f, "-o", out, *flags], env=env, text=True,
                           stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        if "internal error" in p.stderr or "identity pass and M1" in p.stderr:
            tot["!BAD"] += 1
        for k, v in re.findall(r"\b([A-Za-z0-9_.]+)=(\d+)", p.stderr):
            if pat.search(k):
                tot[k] += int(v)
    return f, tot


total = collections.Counter()
hits = collections.defaultdict(list)
with ThreadPoolExecutor(int(os.environ.get("JOBS", "8"))) as ex:
    for f, tot in ex.map(run, enumerate(files)):
        for k, v in tot.items():
            total[k] += v
            if v:
                hits[k].append(os.path.basename(f))
for k in sorted(total):
    print(k, total[k], hits[k][:6])
