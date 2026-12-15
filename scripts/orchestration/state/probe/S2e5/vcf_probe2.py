import sys
sys.path.insert(0, "/home/dave/dcc-wt/s2e5")
from scripts.tests import test_bind_id as t

lines = [l for l in t.VCF_VOLATILE_EXCLUDED.splitlines() if l.startswith("    {")]
head = "struct S { int a; int b; };\nint sink = 3;\nint cb(int *p) { return *p; }\nint main(int argc, char **argv)\n{\n    int r = 0, a = 1, m[2][3];\n    int (*row)[3] = m;\n    m[0][1] = 4;\n"
for l in lines:
    src = head + l + "\n    return r;\n}\n"
    new = t.compile_source(src, (), audit=True)
    print(new.returncode, t.counter(new, "S2e5.id_insns_volatile"), t.counter(new, "M1.rewrite.volatile"), l.strip())
