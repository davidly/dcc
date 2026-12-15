#!/bin/bash
# varsize.sh <dir> : for every v-only-*.c in <dir> print occurrence index and .mac line counts parent -> P1 (plain)
d=$1
for f in "$(readlink -f "$d")"/v-only-*.c; do
    pb=$(cd /home/dave/dcc-wt/s3p7c-base && timeout -k 5 60 ./dcc -I. "$f" -o /dev/stdout 2>/dev/null | wc -l)
    pp=$(cd /home/dave/dcc-wt/s3p7c && timeout -k 5 60 ./dcc -I. "$f" -o /dev/stdout 2>/dev/null | wc -l)
    echo "$(basename "$f") $pb $pp $((pp - pb))"
done
