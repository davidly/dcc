#!/bin/sh
# chkm.sh file.c plain|stk|nonarrow [peep|nopeep]: chk.sh with the dcc-stack-check / dcc-no-narrow option; exit 0 same
f=$(readlink -f "$1"); m=${2:-plain}; p=${3:-nopeep}
REPO=${REPO:-$(git rev-parse --show-toplevel)}
d=$(dirname "$f")/w-$(basename "$f" .c)-$m-$p
sc=false; nn=false
[ "$m" = stk ] && sc=true
[ "$m" = nonarrow ] && nn=true
rm -rf "$d"; mkdir -p "$d"
clang -std=gnu99 -Wno-everything -Werror=return-type -Werror=implicit-function-declaration -Werror=uninitialized -Werror=sometimes-uninitialized -Werror=format -Werror=int-conversion -Werror=incompatible-pointer-types -Werror=implicit-int -fsigned-char -fno-common -ffp-contract=off -fsanitize=address,undefined -fno-sanitize-recover=all -fno-pie -no-pie "$f" -o "$d/host" > "$d/clang.log" 2>&1 || { echo CLANGFAIL; head -3 "$d/clang.log"; exit 2; }
"$d/host" > "$d/expected" 2>"$d/host.err" || { echo HOSTFAIL; exit 2; }
cd "$REPO" || exit 2
./dccmake dcc-input="$f" dcc-output=T dcc-build-dir="$d/b" dcc-peep=$( [ "$p" = peep ] && echo true || echo false ) dcc-stack-check=$sc dcc-no-narrow=$nn dcc-stack-bytes=${STK:-4096} dcc-floatio=true dcc-flongio=true ntvcm-tool=ntvcm > "$d/log" 2>&1 || { echo BUILDFAIL; grep -i "error\|undefined" "$d/log" | head -3; exit 2; }
(cd "$d/b" && timeout 20 ntvcm -s:0 T.COM | tr -d '\r' > ../actual)
diff "$d/expected" "$d/actual" && { echo SAME; exit 0; }
exit 1
