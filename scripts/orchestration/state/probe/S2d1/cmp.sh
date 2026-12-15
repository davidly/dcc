#!/bin/bash
# usage: cmp.sh "<S2D1_OFF value>" files... ; prints differing files (plain mode)
off="$1"; shift
for f in "$@"; do
  /home/dave/dcc-wt/s2d1-base/dcc $f -o build/q/a.mac >build/q/a.txt 2>&1
  S2D1_OFF="$off" ./dcc $f -o build/q/b.mac >build/q/b.txt 2>&1
  if ! diff -q <(tail -n +2 build/q/a.mac) <(tail -n +2 build/q/b.mac) >/dev/null || ! diff -q build/q/a.txt build/q/b.txt >/dev/null; then echo -n "$(basename $f .c) "; fi
done; echo
