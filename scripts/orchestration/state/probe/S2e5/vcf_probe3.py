import sys
sys.path.insert(0, "/home/dave/dcc-wt/s2e5")
from scripts.tests import test_bind_id as t

lines = [l for l in t.VCF_CONST.splitlines() if l.startswith("    {") or l.startswith("    for")]
head = "enum { en = 4 };\nint sink;\nint f(int argc)\n{\n    int r = 0, a = 3, ar[4];\n    ar[0] = 1;\n"
for l in lines:
    src = head + l + "\n    return r;\n}\nint main(void){return f(1);}\n"
    new = t.compile_source(src, (), audit=True)
    print(new.returncode, t.counter(new, "S2e5.id_insns_const"), t.counter(new, "M1.rewrite_site.const.load.name"),
          t.counter(new, "M1.rewrite.const"), l.strip())
