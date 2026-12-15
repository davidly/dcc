#!/bin/sh
# fc.sh <T.MAC>: instruction-line count per function (comments, labels and blank lines excluded)
awk '/^; (static )?function /{name=$NF} /^[ \t]+[a-z]/{ if(name!="") n[name]++ } END{for(k in n) printf "%s=%d ", k, n[k]; print ""}' "$1"
