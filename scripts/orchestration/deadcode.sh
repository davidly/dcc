#!/usr/bin/env bash
# deadcode.sh <repo-or-worktree> [out-file]
#
# Lists code in src/dcc that nothing uses any more, from a scratch build (the repo is not touched):
#   fn:    functions/variables the linker discards with --gc-sections because nothing reachable from main() uses them
#          (finds dead call chains too, not only symbols with zero callers)
#   warn:  static functions/variables the compiler reports as unused (-Wunused-function/-variable)
#   macro: #define names that occur exactly once in src/dcc and tests/host (their own definition)
# Names that tests/host still references are tagged "(host-test)": move them under a test-only guard or delete the test use.
# Output: one "<kind> <name>" per line, sorted. Diff two outputs (base vs batch) to find newly orphaned code.
REPO=$(readlink -f "${1:?usage: deadcode.sh <repo> [out-file]}") || exit 2
OUT=${2:-/dev/stdout}
SHA=$(git -C "$REPO" rev-parse --short HEAD)
B=/tmp/dead-$(basename "$REPO")-$SHA
rm -rf "$B"; mkdir -p "$B/out"
cmake -S "$REPO/src/dcc" -B "$B" -DDCC_RUNTIME_OUTPUT_DIRECTORY="$B/out" \
  -DCMAKE_C_FLAGS="-ffunction-sections -fdata-sections -fno-inline -fno-ipa-cp -fno-ipa-sra -fno-partial-inlining" \
  -DCMAKE_EXE_LINKER_FLAGS="-Wl,--gc-sections -Wl,--print-gc-sections" >/dev/null 2>"$B/cmake.err" || { cat "$B/cmake.err"; exit 2; }
cmake --build "$B" --target dcc --parallel 8 >"$B/build.log" 2>&1 || { tail -20 "$B/build.log"; exit 2; }
{
  # (NAME.str1.8 is the merged strings of a function that may be live)
  # linker-discarded sections: "removing unused section '.text.name' in file 'x.o'"
  sed -n "s/.*removing unused section '\.\(text\|data\|rodata\|bss\)\.\([A-Za-z_][A-Za-z0-9_.]*\)' in file.*/fn \2/p" "$B/build.log" \
    | grep -v -E '^fn ((str|cst)[0-9]|.*\.(str|cst)[0-9]|unlikely|startup|hot)' | sed 's/^fn \([A-Za-z0-9_]*\)\..*/fn \1/'
  # compiler warnings about unused statics
  sed -n "s/.*warning: ['‘]\([A-Za-z_][A-Za-z0-9_]*\)['’] defined but not used.*/warn \1/p" "$B/build.log"
  # macros defined and never mentioned again
  python3 - "$REPO" <<'EOF'
import re, sys, pathlib
root = pathlib.Path(sys.argv[1])
files = list((root/'src/dcc').glob('*.[ch]')) + list((root/'tests/host').glob('*.c'))
text = {f: f.read_text(errors='replace') for f in files}
alltext = "\n".join(text.values())
for f in (root/'src/dcc').glob('*.[ch]'):
    for m in re.finditer(r'^[ \t]*#[ \t]*define[ \t]+([A-Za-z_][A-Za-z0-9_]*)', text[f], re.M):
        name = m.group(1)
        if name.startswith('_') or name.endswith('_H') or name.endswith('_H_'):
            continue
        if len(re.findall(r'\b' + re.escape(name) + r'\b', alltext)) == 1:
            print('macro', name)
EOF
} | sort -u > "$B/dead.txt"
# tag names that host tests still reference
while read -r kind name; do
  if git -C "$REPO" grep -qw -- "$name" -- tests/host 2>/dev/null; then echo "$kind $name (host-test)"; else echo "$kind $name"; fi
done < "$B/dead.txt" > "$OUT"
echo "deadcode: $(wc -l < "$B/dead.txt") entries ($SHA); scratch $B" >&2
