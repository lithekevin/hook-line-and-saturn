#!/usr/bin/env bash
# How the hauls went early, in the middle and late on a planet. Usage: Tools/minutes.sh label ...   (after WATCH=60 Tools/fast.sh ...)
cd "$(dirname "$0")/.."
for n in "$@"; do
	grep -h " W " "Saved/fast_$n.txt" | sed -E 's/.*s([0-9]) T *([0-9.-]+) .*haul *([0-9.]+) s *([0-9]+)\/ *([0-9]+) full *([0-9]+)%.*side *([0-9]+)% idle.*power ([0-9.]+).*moons ([0-9]).*bodies ([0-9]+).*/\1 \2 \3 \4 \5 \6 \7 \8 \9/' |
		awk -v n="$n" '{t=$2; k=(t<4)?0:(t<9)?1:2; c[k]++; h[k]+=$3; f[k]+=$6; s[k]+=$7; if($6<40)low[k]++} END {for(k=0;k<3;k++) if(c[k]) printf "%s  tenfolds %s: %2d min, a haul every %4.1f s, full %3d%%, from helpers %2d%%, minutes with few full lines %d\n", n, (k==0)?"0-4":(k==1)?"4-9":"9+ ", c[k], h[k]/c[k], f[k]/c[k], s[k]/c[k], low[k]}'
done
