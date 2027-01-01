#!/bin/sh
# chk.sh file.c [peep|nopeep]; exit 0 same, 1 differ, 2 other failure
# Worktree-safe version of build/oracle-fix/chk.sh. Set REPO to the worktree to test
# (default: the git toplevel of the current directory). Keep probe files OUTSIDE the repo
# (e.g. ~/dcc-plan/probe/<batch>/p01.c); the base name must be CP/M 8.3 (<= 8 chars).
# Work dir w-<name>-<mode> is created next to the probe; delete it when done.
f=$(readlink -f "$1"); p=${2:-nopeep}
REPO=${REPO:-$(git rev-parse --show-toplevel)}
d=$(dirname "$f")/w-$(basename "$f" .c)-$p
rm -rf "$d"; mkdir -p "$d"
clang -std=gnu99 -Wno-everything -Werror=return-type -Werror=implicit-function-declaration -Werror=uninitialized -Werror=sometimes-uninitialized -Werror=format -Werror=int-conversion -Werror=incompatible-pointer-types -Werror=implicit-int -fsigned-char -fno-common -ffp-contract=off -fsanitize=address,undefined -fno-sanitize-recover=all -fno-pie -no-pie "$f" -o "$d/host" > "$d/clang.log" 2>&1 || { echo CLANGFAIL; head -3 "$d/clang.log"; exit 2; }
# A wrong program can print or allocate without end: keep 1 MB of its output and 1 GB of
# memory, and stop it after 20 s.
(export ASAN_OPTIONS="hard_rss_limit_mb=1024:${ASAN_OPTIONS:-}"; ulimit -c 0; ulimit -f 2048; timeout 20 "$d/host" > "$d/expected" 2>"$d/host.err") || { echo HOSTFAIL; exit 2; }
cd "$REPO" || exit 2
unset DCC_RUNTIME  # test the runtime of the tree, not an installed one
./dccmake dcc-input="$f" dcc-output=T dcc-build-dir="$d/b" dcc-peep=$( [ "$p" = peep ] && echo true || echo false ) dcc-stack-check=false dcc-stack-bytes=${STK:-4096} dcc-floatio=true dcc-flongio=true ntvcm-tool=ntvcm > "$d/log" 2>&1 || { echo BUILDFAIL; grep -i "error\|undefined" "$d/log" | head -3; exit 2; }
(cd "$d/b" && timeout 20 ntvcm -s:0 T.COM | head -c 1048576 | tr -d '\r' > ../actual)
diff "$d/expected" "$d/actual" > "$d/diff"; same=$?; head -n 200 "$d/diff"; [ $same = 0 ] && { echo SAME; exit 0; }
exit 1
