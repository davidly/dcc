import sys
sys.path.insert(0, "/home/dave/dcc-wt/s2e5")
from scripts.tests import test_bind_id as t

keys = ("S2e5.id_insns_volatile", "S2e5.id_insns_const", "S2e5.id_insns_float",
        "S2c2.id_insns", "S2c2.id_m1_agree", "M1.rewrite.volatile", "M1.rewrite.const",
        "M1.rewrite.float", "S2e5.guard_visible.volatile", "S2e5.guard_visible.const",
        "S2e5.guard_visible.float", "S2c2.id_unpublished_live")
for name, src in t.VCF_PROGRAMS + t.VCF_INVALID:
    old = t.compile_source(src, (), compiler=t.PARENT)
    new = t.compile_source(src, (), audit=True)
    print(name, "rc", old.returncode, new.returncode, "same-mac", old.mac == new.mac)
    if new.returncode:
        print("   ERR", new.stderr.strip().splitlines()[:3])
    print("   ", {k.split(".", 1)[1]: t.counter(new, k) for k in keys if t.counter(new, k)})
