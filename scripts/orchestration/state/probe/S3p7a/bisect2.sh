#!/bin/bash
# bisect.sh <file.c> [env assignments...] : for each ais call site, turn only that site back to the by-name answer
# prints the sites whose disabling makes T.MAC (ignoring the version comment) identical to the base compiler's
f=$1; shift
d=/home/dave/dcc-plan/probe/S3p7a
$d/mk.sh /home/dave/dcc-wt/s3p7a-base $f $d/o-bis-b
for s in $(cat $d/sites.txt); do
  env "$@" DCC_S7A_OFF=$s $d/mk.sh /home/dave/dcc-wt/s3p7a $f $d/o-bis-s
  if diff <(grep -v '^; built' $d/o-bis-b/T.MAC) <(grep -v '^; built' $d/o-bis-s/T.MAC) >/dev/null 2>&1; then echo "SAMEASBASE $s"; fi
done
