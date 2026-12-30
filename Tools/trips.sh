#!/usr/bin/env bash
# What a whole campaign looked like: how long each trip and each big fight took. Usage: Tools/trips.sh label ...   (after WATCH=60 NEWS=1 Tools/fast.sh 70 "label|...")
cd "$(dirname "$0")/.."
for n in "$@"; do
	echo "##### $n"
	sed -E 's/^LogSaturn: Display: SCRIPT +[0-9.]+ +//' "Saved/fast_$n.txt" | awk '
	/WHOPPER COMES/ { t = $2 }
	/WHOPPER GONE|GOT AWAY/ { print "  " $0 }
	/WHOPPER DOWN/ { printf "  minute %5.1f  %-16s down, planet took %.1f min, fight %d s\n", $2 / 60, substr($0, index($0, "DOWN") + 5), ($2 - last) / 60, $2 - t; last = $2 }
	/STUCK|Error|Ensure|Fatal/ && !/Null player|HttpListener|ModelContextProtocol/ { print "  " substr($0, 1, 200) }
	/^exit/ { print "  " $0 }'
done
