"""Every exact kernel supports the printf conversions its calls need (BUG-285,
BUG-287).

The programs hold one function per kernel that calls the printf family without
installing %x or %o itself, or without the long or float entry. Their formats
are rewritten to need them, and the functions that support a conversion are
compared with a -g build, which uses no exact kernel. Nothing is run:
tests/tbug285.c and tests/tbug287.c check the output."""

from __future__ import annotations

import concurrent.futures
import os
import re
import shutil
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
WORK = ROOT / "build" / f"kernel-prints-{os.getpid()}"
DCC = ROOT / ("dcc.exe" if sys.platform == "win32" else "dcc")
PROGRAMS = """
a1 adaint bint cint cobint e fint forint nqueens pint sieve sieveu tabsidm
tappend tarray tarray6 tasm tasmcoll tbdos tbits32 tbufex tc89c2 tc89core
tc89fcmp tc89flta tc89fptr tc99varm tcmpq tcpirlp tctrlz tdirpat tdivmod
tdrive tenum terrno texec texsort texstrct tfcarg2d tfeof tfio tfpcall tfpos
thoistbc tidxasgn tkandr tlimits tlmod tlmul tlongfn tlongsub tm1mu tmakewc
tmuldiv tmulpow2 too tpadread tphi tpi tportio tpostinc tpostut tpreinc
tprintf tpromo32 tptrcnd tptrdiff trenamex trenwild trw trwold ts32 tshlmac
tsnprtf tsparse tsretret tstar tstretst tstring tstruct tstructp tsvbuf2
tswitch tunaryp tunion2 tvariad twild wumpus
""".split()
FAMILY = "(_(?:pf|sp|fp|vp|vs|vf|sn|vn))"
SUPPORT = {"x": "(__pfehx)", "X": "(__pfehx)", "o": "(__pfeoc)",
           "ld": FAMILY + "(?:lng|lio)", "f": FAMILY + "(?:fio|lio)"}
# This kernel leaves out the call itself (BUG-286).
NO_CALL = {"pint:_Z0083 %ld", "pint:_Z0083 %f"}


def rewrite(source: str, conversion: str) -> str:
    """Make every int conversion in a string literal the given one."""
    return re.sub(
        r'"(?:[^"\\\n]|\\.)*"',
        lambda text: re.sub(r"(%[-0 ]*\d*)[diu]", r"\1" + conversion, text[0]),
        source)


def functions(path: Path, options: list[str]) -> dict[str, str]:
    output = path.with_suffix(".mac" + "".join(options))
    subprocess.run([str(DCC), "-I", str(ROOT), "-I", str(ROOT / "tests"),
                    *options, str(path), "-o", str(output)],
                   check=True, capture_output=True, timeout=60)
    text = output.read_text(encoding="latin-1")
    return dict(re.findall(
        r"^;@dcc\.lto begin (\S+)\n(.*?)^;@dcc\.lto end \1$", text, re.M | re.S))


class KernelPrints(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        WORK.mkdir(parents=True, exist_ok=True)
        cls.addClassCleanup(shutil.rmtree, WORK, ignore_errors=True)

    def lacking(self, program: str, conversion: str) -> list[str]:
        path = WORK / f"{program}-{conversion}.c"
        source = (ROOT / "tests" / f"{program}.c").read_text(encoding="latin-1")
        path.write_text(rewrite(source, conversion), encoding="latin-1")
        call = re.compile(rf"\tcall {SUPPORT[conversion]}\n")
        plain = functions(path, [])
        return [f"{program}:{name} %{conversion}"
                for name, body in functions(path, ["-g"]).items()
                if name in plain and
                set(call.findall(body)) - set(call.findall(plain[name]))]

    def test_conversions_are_supported(self) -> None:
        jobs = [(p, c) for p in PROGRAMS for c in SUPPORT]
        with concurrent.futures.ThreadPoolExecutor(4) as pool:
            found = pool.map(lambda job: self.lacking(*job), jobs)
        self.assertEqual({name for names in found for name in names}, NO_CALL)


if __name__ == "__main__":
    unittest.main()
