#!/bin/sh
# hoist.sh WT DIR N [peep]: run each host-clean program as is and with its nested block hoisted to
# function scope (`if (k < 2) {` -> `{` is dropped); both outputs come from dcc, so int width cannot differ.
export W=$1 P=${4:-false} T=$(mktemp -d)
trap "rm -rf $T" EXIT
ls "$2"/*.c | head -"$3" | xargs -P 14 -I{} sh -c '
b=$(basename "$1" .c); d=$T/$b; mkdir -p $d/a $d/h; cp "$1" $d/a/T.c
python3 - "$1" $d/h/T.c <<"X"
import sys
s=open(sys.argv[1]).read()
i=s.index(" if (k < 2) {\n"); j=s.index("\n }\n}\nint main")
open(sys.argv[2],"w").write(s[:i]+s[i+len(" if (k < 2) {\n"):j]+"\n}\nint main"+s[j+len("\n }\n}\nint main"):])
X
clang -std=gnu99 -Wno-everything -fsanitize=address,undefined -fno-sanitize-recover=all $d/a/T.c -o $d/c && $d/c >/dev/null 2>&1 || { rm -rf $d; echo "UB"; exit; }
for v in a h; do (cd $W; ./dccmake dcc-input=$d/$v/T.c dcc-output=T dcc-build-dir=$d/$v/b dcc-peep=$P dcc-stack-check=false dcc-stack-bytes=4096 dcc-floatio=true dcc-flongio=true ntvcm-tool=ntvcm >$d/$v/log 2>&1) || { echo "BUILD-$v $b"; continue; }; (cd $d/$v/b && timeout 20 ntvcm -s:0 T.COM >../out 2>&1); done
[ -f $d/a/out ] && [ -f $d/h/out ] && { cmp -s $d/a/out $d/h/out && echo SAME || echo "DIFF $b // $(tail -c 70 $d/a/out | tr "\n" " ") // $(tail -c 70 $d/h/out | tr "\n" " ")"; }; rm -rf $d' _ {} > $T/r
echo "$W: $(sed 's/ .*//' $T/r | sort | uniq -c | tr '\n' ' ')"; grep -m12 'DIFF\|BUILD-a' $T/r;