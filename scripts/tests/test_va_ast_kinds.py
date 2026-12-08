"""Every AST walker must handle the typed va_* nodes.

AST_VA_START/ARG/END/COPY are bound at AST build. One program holding each of
them, over a plain cursor and every other cursor shape and inside the
contexts walkers special-case (sizeof operand, loop body, condition, struct
member base, discarded value), must build with every code path: strict MIR
completeness (no opaque node), debug metadata, stack checking and the
optimiser levels.
"""

import os
from pathlib import Path
import re
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]

SOURCE = r"""
#include <stdarg.h>

struct P { int a; int b; };
struct H { int k; va_list ap; };

static int take(va_list *q)
{
    return va_arg(*q, int);
}

int walk(int n, ...)
{
    va_list ap, cp;
    va_list *q = &ap;
    va_list aps[2];
    struct H h;
    struct H *ph = &h;
    struct P p;
    int i, s = 0;

    va_start(ap, n);
    va_copy(cp, ap);
    va_start(h.ap, n);
    va_start(aps[1], n);
    va_start(ph->ap, n);
    s += (int)sizeof(va_arg(ap, struct P)) + (int)sizeof(va_arg(*q, long));
    for (i = 0; i < 3; i++)
        s += va_arg(ap, int) + take(q);
    if (va_arg(cp, int) > 0)
        s += va_arg(h.ap, int);
    p = va_arg(aps[1], struct P);
    s += va_arg(*q, struct P).b + va_arg(ph->ap, struct P).a;
    va_arg(ap, struct P);
    s += *va_arg(cp, int *) + va_arg(ph->ap, struct P *)->a;
    va_end(ap);
    va_end(cp);
    va_end(h.ap);
    va_end(aps[1]);
    va_end(ph->ap);
    return s + p.a;
}
"""

KINDS = ("va-start", "va-arg", "va-end", "va-copy")


@unittest.skipUnless((ROOT / "dcc").is_file(), "built dcc required")
class VaAstKindTests(unittest.TestCase):
    def test_every_walker_accepts_each_va_kind(self):
        with tempfile.TemporaryDirectory(dir=ROOT / "build", prefix="va-ast-") as directory:
            path = Path(directory)
            source = path / "walk.c"
            source.write_text(SOURCE)
            for strict in (False, True):
                environment = dict(os.environ, DCC_AST_DUMP="1")
                for name in ("DCC_MIR_REQUIRE_COMPLETE", "DCC_MIR_REQUIRE_EMIT"):
                    if strict:
                        environment[name] = "1"
                    else:
                        environment.pop(name, None)
                for options in ((), ("-O0",), ("-O2",), ("-fstack-check",), ("-gline",), ("-g",)):
                    with self.subTest(strict=strict, options=options):
                        result = subprocess.run(
                            [str(ROOT / "dcc"), "-I", str(ROOT), *options,
                             str(source), "-o", str(path / "WALK.MAC")],
                            env=environment, capture_output=True, text=True, timeout=60,
                        )
                        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                        dump = result.stdout + result.stderr
                        for kind in KINDS:
                            self.assertIn(kind, dump)
                        self.assertNotIn("unknown", dump)

    def test_last_kind_is_the_last_enumerator(self):
        header = (ROOT / "src/dcc/dcc_ast.h").read_text()
        code = re.sub(r"/\*.*?\*/", "", header, flags=re.S)
        body = code[code.index("enum AstKind"):]
        body = body[body.index("{") + 1:body.index("}")]
        last = re.findall(r"\bAST_[A-Z0-9_]+\b", body)[-1]
        self.assertIn("#define AST_LAST_KIND " + last, code)


if __name__ == "__main__":
    unittest.main()
