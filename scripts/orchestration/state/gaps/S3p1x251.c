/* S3p1x251 (silent wrong output on write failure, pre-existing, found by S3p1 Phase 0 G1 investigation).
   dcc ignores write errors on its output: dcc.c fclose(g_emit_sink.stream) is unchecked and there is no
   ferror() check, so a failed write (ENOSPC, EDQUOT, EIO) gives exit code 0, empty stderr and a truncated .MAC.
   Repro (any program): (trap '' XFSZ; ulimit -f 1; dcc tests/tdecinit.c -o x.mac; echo rc=$?)  prints rc=0 and
   x.mac is 1024 bytes instead of ~3.8 KB. The same signature (equal rc/stderr, shorter MAC) appeared as the
   intermittent RG "mac" diffs under heavy load. Deferred static bodies use tmpfile() (dcc_func.c) with the same
   unchecked writes. Fix: check fflush/ferror/fclose of the output and of the deferred-body stream, fatal on error. */
int main(void) { return 0; }
