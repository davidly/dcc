# TOOL1a report: rgsplit extensions, oraclesplit, sansplit

All files are in `/home/dave/dcc-plan/bin-next/`. Nothing in `bin/` or any repo was touched.
Test trees: `/home/dave/dcc-wt/tool1` (main dfc5696d, built), `/home/dave/dcc-wt/tool1b` (fa678690 = integration commit, built; used as
cur in the REGRESSION demo). Both are left for the orchestrator. Logs: `/home/dave/dcc-plan/probe/TOOL1a/*.log`.

## Promote (copy to bin/)
`rgsplit.py rg-run.sh oraclesplit.py sansplit.py splitlib.py dcc-fixture.sh README.tools`
(`fuzzsplit.py hosts-status.py verify-batch.py chk.sh` are unchanged copies; no promotion needed. The new tools import `fuzzsplit` from
their own directory.) `README.tools` documents all tools; each tool has the full docs in its module docstring plus `--selftest`.

## Tools
### rgsplit.py / rg-run.sh (backward compatible)
- Per-mode env: `--modes "plain: audit:@DCC_BIND_AUDIT=1 ver:@DCC_S3P4_VERIFY=1,DCC_S3P4_ABORT=1 g:-g@X=1"`; `tag:opts@N=V,N=V`, values
  `[A-Za-z0-9_.:/=+-]`, validated; applies to both compilers of that mode only; global `--env` unchanged. Duplicate tags rejected.
- `--leak-check`: `LEAK <file> <tag>` when cur .mac has more `#d[0-9]` than parent's; scanned on the host in rg-run.sh (`RG_LEAK`), no cost
  when off; `RG FAIL` on any LEAK.
- `-c` mode: `--modes "c:-c"` works unchanged (`dcc -c f.c -o x.mac` writes exactly the `-o` file; MAC text compared plus stdout/stderr/rc).
- `--stats`: `STAT` lines per task from rg-run.sh (`RG_STATS`), per-mode `STATS <mode>: files N identical N | rc cur 0:a 1:b other:c parent ... |
  lines parent P cur C net +D, larger L smaller S` and up to 10 `STATS <mode>: top +D file (P -> C)`.
- `--extra`/`--no-tests` runs never write `hosts.stats.json`/`hosts.rgcost.json` (guarded by `learn`).

### oraclesplit.py `<cur> <parent> <task> --extra DIR [--tests] [--modes default,nonarrow[,nopeep]] [--timeout S] [--keep-same-wrong DIR]`
clang oracle (chk.sh flags) once per file per host; dccmake + `ntvcm -s:0 T.COM` for both trees and each mode; classes OK/FIX/SAME-WRONG/
DIFF-WRONG/REGRESSION (+MODEDIV; MODEDIV-OLD when the parent diverges too, non-blocking); NOORACLE for clang-rejected / failing programs.
Writes `<cur>/build/oraclesplit/<task>.tsv`; `ORACLE PASS|FAIL`; exit 0 only on PASS. Hosts missing clang/ntvcm are excluded with a message.
Per-file scratch deleted per file; remote dir removed on rc=0.

### sansplit.py `<cur> <task> --extra DIR [--tests] [--modes ...] [--leaks] [--keep] [--timeout S]`
Every host (local included) builds a COPY of the tree with `CFLAGS="-std=c11 -w -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined
-fno-sanitize-recover=all" build-dcc.py --skip-debug-host --no-static` (the repo's `./dcc` is never replaced), compiles every file in every
mode (default `plain g gline nonarrow`) with `ASAN_OPTIONS=detect_leaks=0:abort_on_error=0`. Prints `SAN file mode line`, de-duplicated
`SAN-SITE Nx func file:line`, `SAN PASS|FAIL`. rc 1 diagnostics are not findings; rc>=128/negative and timeouts are.

## Proof evidence (7 of 7 pass)
| # | Proof | Result |
|---|-------|--------|
| 1 | rgsplit old vs new DIFF sets (`--no-tests --extra S3p1/cr/m2 --extra TOOL1a/tn`, main vs integration, 28 files x 5 modes, all hosts) | `old1.log` / `new1.log`: 8 DIFF lines each, `diff` of sorted sets empty. Stats files: md5 changed, but only by other agents' runs (the writer is behind `learn`, false for `--extra`) |
| 2 | per-mode env reaches both compilers only (`probe/TOOL1a/scr/envcc.sh` stand-in logging env, rg-run.sh directly) | `g:-g@X=1` -> both compilers `X=1`, `Y` unset; `c:-c@X=2,Y=3.5` both `X=2 Y=3.5`; `plain:` neither; global `G=global` in all. Real run with `audit:@DCC_BIND_AUDIT=1` also OK |
| 3 | `--leak-check` | scanner unit test in `--selftest`; `rg-run.sh --leak-test` on fixtures `scr/leak.mac`/`clean.mac` (LEAK/ok/ok/ok); real run on S3p5a/cr (173 files x 3 modes, main vs base7318) 0 LEAK |
| 4 | `-c` mode | real runs: `c:-c` identical stats shape; `.mac` of `-c` has fewer lines (no runtime) and differs where plain differs |
| 5 | `--stats` main vs base7318 (`stat1.log`, 173 files x 3 modes, local+mint) | plain: identical 82/173, net +2033 lines, larger 75 smaller 14, rc 1 count 13 vs 14; nonarrow identical 168/173; top-10 tables printed |
| 6 | oraclesplit classes, multi-host, local-identical, cleanup | main vs integration over 16 programs: OK, FIX (tnarwin1), SAME-WRONG (`S3p5ax282-constfold`, `o10` CE), NOORACLE (o11 syntax error, o12 rc 3); REGRESSION + MODEDIV on swapped trees (`tool1b` as cur, tool1 as parent: tnarwin1 default REGRESSION, `ORACLE FAIL`, rc 1); `t1o1` (local only) vs `t1o2` (local+mint, 9/7 files) sorted TSV identical; `--keep-same-wrong` wrote `t1o2x01-*.c`; no `~/dcc-sync-orch-oracle-*` left on any host. Large run `--tests` (826 files, 1194 (file,mode) OK, FIX 3, SAME-WRONG 41, 207 NOORACLE) PASS in 89 s on local+mint |
| 7 | sansplit | selftest with fixture compiler (parser, aggregation, worker end to end); real clean run over `probe/S3p5a/cr` (173 files x 4 modes = 692 compiles, local+mint, 215 s) `SAN PASS`; failure path shown with `--timeout 0` (4 `SAN ... timeout`, SAN-SITE, `SAN FAIL`, rc 1); `--keep` confirmed the built `dcc` links `__asan`/`__ubsan` symbols |
Also the classification (`classify_pair`), env-spec parser, stats parser and leak scanner have `--selftest` unit tests (all PASS).

## Limits / notes
- bee was busy during all runs (other agents' fuzz job), so real runs used local+mint; the three-host path is the same code (bee worked in the old/new rg runs).
- oraclesplit/sansplit write no hosts.stats.json; weights come from other windows (`measured-other-window`), so shares are approximate (local 84 s vs mint 34 s on the tests run).
- No real sanitizer finding exists on main for the corpus; the finding path is proven with the fixture and the timeout failure path.
- SAME-WRONG on `--tests` is dominated by tests that are not clang-comparable (16-bit int, CP/M file names); use `--extra` with fixed-width programs for gating.
- dcc `-c` without `-o` writes `out.mac` (rg-run always passes `-o`).
- UBSan runs with `-fno-sanitize-recover=all`, so one finding per compile.
- Remote dirs `~/dcc-sync-orch-fz-*` seen on hosts belong to other agents.
