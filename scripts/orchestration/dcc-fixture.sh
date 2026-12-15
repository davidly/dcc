#!/bin/sh
# Stand-in for a sanitizer-built dcc (test fixture of sansplit.py --selftest): behaviour is chosen by the source text.
#   dcc-fixture.sh [options] file.c -o out.mac
#   source holds `FIX_UBSAN`  -> UBSan style report + stack on stderr, exit 1
#   source holds `FIX_ASAN`   -> ASan style report + stack on stderr, exit 1
#   source holds `FIX_SEGV`   -> exit 139 with no message
#   source holds `FIX_DIAG`   -> an ordinary diagnostic, exit 1 (NOT a finding)
#   anything else             -> writes out.mac, exit 0
for a in "$@"; do case "$a" in *.c) src=$a;; esac; done
while [ $# -gt 0 ]; do [ "$1" = -o ] && out=$2; shift; done
if grep -q FIX_UBSAN "$src"; then
    echo "src/dcc/parse.c:812:17: runtime error: signed integer overflow: 2147483647 + 1 cannot be represented in type 'int'" >&2
    echo "    #0 0x5581 in parse_expr /home/x/src/dcc/parse.c:812:17" >&2
    echo "    #1 0x5582 in main /home/x/src/dcc/main.c:40:5" >&2
    exit 1
fi
if grep -q FIX_ASAN "$src"; then
    echo "==1==ERROR: AddressSanitizer: heap-buffer-overflow on address 0x6020 at pc 0x1 bp 0x2 sp 0x3" >&2
    echo "    #0 0x1 in __interceptor_memcpy (/usr/lib/libasan.so+0x1)" >&2
    echo "    #1 0x2 in grow_buf /home/x/src/dcc/buf.c:77:9" >&2
    echo "SUMMARY: AddressSanitizer: heap-buffer-overflow /home/x/src/dcc/buf.c:77:9 in grow_buf" >&2
    exit 1
fi
grep -q FIX_SEGV "$src" && exit 139
if grep -q FIX_DIAG "$src"; then echo "$src:3: error DCC-E1003: malformed statement" >&2; exit 1; fi
echo "; fixture" > "$out"
exit 0
