#!/usr/bin/env bash
# Plays the real game without drawing it, about 25 times faster than the clock. Several test players at once, each in a game of its own.
# Usage: Tools/fast.sh minutes "label|skill|extra script lines (separated by ;, those with a time come after the test player has started)|other numbers (see Tune in SatScript.cpp)" ...
# env: WATCH=60 (seconds between two lines), NEWS=1 (what happened in between), KEEP=1 (keeps the world as Saved/Runs/label.json), URL="?test", ROWS (lines per player, 2000)
cd "$(dirname "$0")/.."
MIN="$1"; shift
START=$(date +%s)
for a in "$@"; do
	IFS='|' read -r NAME SKILL MORE TUNE <<< "$a"
	{ echo "# written by Tools/fast.sh"; echo "0.5 watch ${WATCH:-60}$([ -n "$NEWS" ] && echo ' news')"; echo "$MORE" | tr ';' '\n' | grep -vE '^([0-9]|$)' | sed 's/^/0.8 /'; echo "1.0 bot $SKILL"; echo "$MORE" | tr ';' '\n' | grep -E '^[0-9]'; [ -n "$KEEP" ] && echo "$((MIN*60)) keep $NAME"; echo "$((MIN*60+2)) quit"; } > "Tools/scripts/fast_$NAME.txt"
	WIDE=700 LINES_MAX=100000 RES_X=640 RES_Y=360 bash Tools/play.sh "fast_$NAME" "${URL:-?test}" -UseFixedTimeStep -FPS=${FPS:-40} -nullrhi -nosound ${TUNE:+"-tune=$TUNE"} > "Saved/fast_$NAME.txt" 2>&1 &
done
wait
for a in "$@"; do
	NAME="${a%%|*}"; echo "##### $NAME"
	grep -E " W |NEWS|STUCK|kept|exit|Error: |Ensure|Fatal|\[Callstack\]" "Saved/fast_$NAME.txt" | grep -v "Null player\|HttpListener\|ModelContextProtocol" | sed -E 's/^LogSaturn: Display: SCRIPT +[0-9.]+ //; s/tenfolds\/min/tf/' | head -${ROWS:-2000}
done
echo "all in $(( $(date +%s) - START )) s"
