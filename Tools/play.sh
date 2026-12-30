#!/usr/bin/env bash
# Run the game off screen with a test script. Usage: Tools/play.sh name [url options] [extra arguments]
# Script: Tools/scripts/name.txt, pictures and log end up in Saved/Shots/name/ (or in Saved/Shots/$AS)
UE="${UE_ROOT:-$(cygpath -m "$HOME")/Epic Games/UE_5.9}"
ROOT="$(cd "$(dirname "$0")/.." && pwd -W)"
NAME="$1"; OPT="${2:-?test}"; shift; shift
OUT="${ROOT:?}/Saved/Shots/${AS:-${NAME:?}}"; mkdir -p "$OUT"; rm -f "${OUT:?}"/*.png "${OUT:?}"/script.txt
# a map option like ?test, or the address of a host to join
case "$OPT" in [0-9]*) URL="$OPT" ;; *) URL="/Game/Sat/Maps/Space$OPT" ;; esac
START=$(date +%s)
"$UE/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "$ROOT/HookLineSaturn.uproject" "$URL" -game -RenderOffScreen -ResX=${RES_X:-1600} -ResY=${RES_Y:-900} -windowed -unattended -nosplash -nosteam -NoLogTimes -NoVerifyGC \
	"-satscript=$ROOT/Tools/scripts/$NAME.txt" "-satout=$OUT" "-abslog=$OUT/log.txt" "$@" > /dev/null 2>&1
CODE=$?
grep -E "SCRIPT|LogSaturn|Error:|Ensure|Assertion|Fatal|Unhandled|=== |\[Callstack\]" "$OUT/log.txt" | grep -v "SCRIPT .* steps from" | cut -c1-${WIDE:-260} | head -${LINES_MAX:-60}
echo "exit $CODE after $(( $(date +%s) - START )) s"
