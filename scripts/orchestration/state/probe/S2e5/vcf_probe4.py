import sys
sys.path.insert(0, "/home/dave/dcc-wt/s2e5")
from scripts.tests import test_bind_id as t

for body in ("for (const int a = 3; r < a * 100; r += a) ;",
             "for (const int a = 3; r < 30; r += a) ;",
             "for (const int b = 3; r < 30; r += b) ;",
             "for (const int a = 3, i = 0; i < 4; i++) r += a;"):
    src = "int f(int argc)\n{\n int r = 0, a = 3;\n %s\n return r + a;\n}\nint main(void){return f(1);}\n" % body
    new = t.compile_source(src, (), audit=True)
    print([ (l) for l in new.stderr.splitlines() if "BIND-STATS" in l and ("const" in l)][:8], body)
