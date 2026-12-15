#!/usr/bin/env python3
"""T1 row-1 census for the FLT (float) and FRONT (frontend) generators.

usage: census2.py COMPILER WORKDIR OUT.tsv   (T1_FLIP in the environment is inherited)
Generates FLT seeds 9408-9447,11294-11333,14552-14591 and FRONT seeds 1-34 with
scripts/clang-oracle-fuzz.py --gen float|frontend, compiles each with DCC_BIND_STATS=1 and
sums every BIND-STATS key per group (total, number of programs that hit it).
"""
import importlib.util
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path("/home/dave/dcc-wt/t1")
spec = importlib.util.spec_from_file_location("bs", ROOT / "scripts" / "bind-stats.py")
bs = importlib.util.module_from_spec(spec)
spec.loader.exec_module(bs)

GROUPS = {
    "FLT": ("float", bs.seed_list("9408-9447,11294-11333,14552-14591")),
    "FRONT": ("frontend", bs.seed_list("1-34")),
}


def gen(kind, seed, directory):
    target = directory / ("s%d.c" % seed)
    r = subprocess.run([sys.executable, str(ROOT / "scripts" / "clang-oracle-fuzz.py"),
                        "--gen", kind, "--generate", str(seed), str(target)],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, cwd=ROOT)
    return target if r.returncode == 0 and target.exists() else None


def main():
    compiler, work, out = sys.argv[1], Path(sys.argv[2]), sys.argv[3]
    work.mkdir(parents=True, exist_ok=True)
    rows = []
    for group, (kind, seeds) in GROUPS.items():
        d = work / group
        d.mkdir(exist_ok=True)
        with ThreadPoolExecutor(max_workers=8) as ex:
            paths = list(ex.map(lambda s: gen(kind, s, d), seeds))

            def run(p):
                if p is None:
                    return None
                stats, err = bs.compile_source(compiler, p, p.with_suffix(".mac"), 0x1000,
                                               [], 240)
                return stats
            res = list(ex.map(run, paths))
        ok = [r for r in res if r is not None]
        tot, apps = {}, {}
        for r in ok:
            for k, v in r.items():
                tot[k] = tot.get(k, 0) + v
                apps[k] = apps.get(k, 0) + 1
        print("%s: %d programs, %d compiled" % (group, len(paths), len(ok)), file=sys.stderr)
        for k in sorted(tot):
            rows.append((k, group, tot[k], apps[k]))
    with open(out, "w") as f:
        f.write("key\tgroup\ttotal\tapps\n")
        for r in rows:
            f.write("%s\t%s\t%d\t%d\n" % r)


main()
