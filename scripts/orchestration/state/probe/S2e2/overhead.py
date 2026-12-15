import glob, os, resource, statistics, subprocess, sys

NEW = "/home/dave/dcc-wt/s2e2/dcc"
BASE = "/home/dave/dcc-wt/s2e2-base/dcc"
files = sorted(glob.glob("/home/dave/dcc-wt/s2e2/tests/*.c"))
subset = sorted(glob.glob("/home/dave/dcc-wt/s2e2/tests/tblk*.c"))
out = "/home/dave/dcc-plan/probe/S2e2/ovh.mac"


def cpu(cmd, flist):
    before = resource.getrusage(resource.RUSAGE_CHILDREN)
    for f in flist:
        subprocess.run([cmd, "-S", f, "-o", out], cwd=os.path.dirname(cmd), stdout=subprocess.DEVNULL,
                       stderr=subprocess.DEVNULL)
    after = resource.getrusage(resource.RUSAGE_CHILDREN)
    return (after.ru_utime - before.ru_utime) + (after.ru_stime - before.ru_stime)


for name, flist in (("corpus", files), ("tblk", subset)):
    n, b = [], []
    for _ in range(5):
        b.append(cpu(BASE, flist))
        n.append(cpu(NEW, flist))
    mb, mn = statistics.median(b), statistics.median(n)
    print("%s files=%d base=%.3fs new=%.3fs overhead=%+.2f%%" % (name, len(flist), mb, mn, (mn / mb - 1) * 100))
