#!/bin/sh
# cmpf.sh <base T.MAC> <cur T.MAC>: per-function instruction-count growth, largest first
sh /home/dave/dcc-plan/probe/S3p7a/fc.sh "$1" | tr ' ' '\n' | grep = > /home/dave/dcc-plan/probe/S3p7a/d/.fb
sh /home/dave/dcc-plan/probe/S3p7a/fc.sh "$2" | tr ' ' '\n' | grep = > /home/dave/dcc-plan/probe/S3p7a/d/.fc
awk -F= 'NR==FNR{b[$1]=$2;next}{c=$2; if(($1 in b)&&b[$1]!=c) printf "%s %d->%d %+d\n",$1,b[$1],c,c-b[$1]}' /home/dave/dcc-plan/probe/S3p7a/d/.fb /home/dave/dcc-plan/probe/S3p7a/d/.fc | sort -k3 -n -t' ' -r | sort -k3.1,3.1 -n | head -0
awk -F= 'NR==FNR{b[$1]=$2;next}{c=$2; if(($1 in b)&&b[$1]!=c) printf "%+d %s %d->%d\n",c-b[$1],$1,b[$1],c}' /home/dave/dcc-plan/probe/S3p7a/d/.fb /home/dave/dcc-plan/probe/S3p7a/d/.fc | sort -n -r
