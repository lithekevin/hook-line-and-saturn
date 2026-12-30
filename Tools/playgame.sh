#!/usr/bin/env bash
# Run the packaged game off screen with a test script. Usage: Tools/playgame.sh name [url options, an address or ?title] [extra arguments]
# CONF=Shipping|Development picks the package in dist/. Pictures and script.txt end up in Saved/Pack/name/
# Saves and settings go to %LOCALAPPDATA%\HookLineSaturn\Saved_Test, so that a test never touches the planets of whoever plays here
ROOT="$(cd "$(dirname "$0")/.." && pwd -W)"
CONF="${CONF:-Shipping}"; NAME="${1:?name of a script}"; OPT="${2:-?test}"; shift; shift
OUT="${ROOT:?}/Saved/Pack/${AS:-$NAME}"; mkdir -p "$OUT"; rm -f "${OUT:?}"/*.png "${OUT:?}"/script.txt "${OUT:?}"/log.txt
EXE="$ROOT/dist/$CONF/Windows/HookLineSaturn/Binaries/Win64/HookLineSaturn.exe"; [ "$CONF" = Shipping ] && EXE="${EXE%.exe}-Win64-Shipping.exe"
case "$OPT" in [0-9]*) URL="$OPT" ;; *) URL="/Game/Sat/Maps/Space$OPT" ;; esac
# the finished game ignores an address on the command line, so there the script driver goes to it from the title
[ "$CONF" = Shipping ] && [ "$OPT" != "?title" ] && set -- "-saturl=$URL" "$@"
START=$(date +%s)
timeout ${LIMIT:-200} "$EXE" "$URL" -RenderOffScreen -ResX=${RES_X:-1600} -ResY=${RES_Y:-900} -windowed -unattended -nosplash -nosteam -saveddirsuffix=${SAVES:-Test} \
	"-satscript=$ROOT/Tools/scripts/$NAME.txt" "-satout=$OUT" "-abslog=$OUT/log.txt" "$@" > /dev/null 2>&1
CODE=$?
[ -f "$OUT/script.txt" ] && head -${LINES_MAX:-60} "$OUT/script.txt" | cut -c1-260
echo "exit $CODE after $(( $(date +%s) - START )) s"
