#!/bin/bash
# pred-fatal.sh <cand.c>: exit 0 while the parent dies with "MIR emission is required" and P1 compiles it (rc 0)
f=$(readlink -f "$1")
out=$(cd /home/dave/dcc-wt/s3p7c-base && timeout -k 2 30 ./dcc -I. "$f" -o /dev/null 2>&1)
case "$out" in *"MIR emission is required"*) ;; *) exit 1;; esac
(cd /home/dave/dcc-wt/s3p7c && timeout -k 2 30 ./dcc -I. "$f" -o /dev/null >/dev/null 2>&1) || exit 1
exit 0
