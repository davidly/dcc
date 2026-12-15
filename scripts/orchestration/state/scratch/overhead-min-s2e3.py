import glob, resource, subprocess

NEW = "/home/dave/dcc-wt/s2e3/dcc"
BASE = "/home/dave/dcc-wt/s2e3-base/dcc"
files = sorted(glob.glob("/home/dave/dcc-wt/s2e3/tests/*.c"))
subset = sorted(glob.glob("/home/dave/dcc-wt/s2e3/tests/tblk*.c"))
out = "/home/dave/dcc-plan/scratch/ovh-s2e3.mac"


def cpu(cmd, f):
    before = resource.getrusage(resource.RUSAGE_CHILDREN)
    subprocess.run([cmd, "-S", f, "-o", out], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    after = resource.getrusage(resource.RUSAGE_CHILDREN)
    return (after.ru_utime - before.ru_utime) + (after.ru_stime - before.ru_stime)


for name, flist in (("corpus", files), ("tblk", subset)):
    tb = tn = 0.0
    for f in flist:
        b, n = [], []
        for _ in range(7):
            b.append(cpu(BASE, f))
            n.append(cpu(NEW, f))
        tb += min(b)
        tn += min(n)
    print("%s files=%d base=%.3fs new=%.3fs overhead=%+.2f%% (per-file min of 7)" % (name, len(flist), tb, tn, (tn / tb - 1) * 100))
