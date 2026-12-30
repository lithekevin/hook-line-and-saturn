#!/usr/bin/env bash
# Finished games play together over a stand-in for Steam (made by Tools/fakesteam of tip-of-the-iceberg). Never reaches the real Steam.
# Usage: Tools/fakesteam.sh folder-of-the-game number:name:script ...     GAMES are copied to Saved/FakeSteam/<TAG> with hard links
#   LAG=60 JITTER=15 LOSS=2  a line like over the internet     INIT2=fail  account 2 is not logged in
set -u
ROOT="$(cd "$(dirname "$0")/.." && pwd -W)"; FROM="$1"; shift; TAG="${TAG:-game}"
KIT="${FAKESTEAM_KIT:-$ROOT/../tip-of-the-iceberg-unreal}"; MINE="$KIT/Saved/FakeSteam/build/steam_api64.dll"
PY="${PYTHON:-/c/Program Files/Blender Foundation/Blender 5.3/5.3/python/bin/python.exe}"
GAME="$ROOT/Saved/FakeSteam/$TAG"; NET="$ROOT/Saved/FakeSteam/net-$TAG"
"$PY" "$KIT/Tools/fakesteam/copy.py" "$FROM" "$GAME" "$MINE" || exit 1
# the one thing that must never happen: the real library in this copy
N=0; while IFS= read -r f; do N=$((N + 1)); cmp -s "$f" "$MINE" || { echo "Not the stand-in: $f"; exit 1; }; done < <(find "$GAME" -iname "steam_api*.dll")
[ "$N" -ge 1 ] && [ -z "$(find "$GAME" -iname 'steamclient*.dll')" ] || { echo "No stand-in, or a real library. Nothing is started."; exit 1; }
rm -rf "${ROOT:?}/Saved/FakeSteam/net-${TAG:?}"; mkdir -p "$NET"
for ONE in "$@"; do
	IFS=: read -r ID NAME SCRIPT <<< "$ONE"; I="INIT$ID"; OUT="$ROOT/Saved/Pack/$TAG-$SCRIPT-$ID"; mkdir -p "$OUT"; rm -f "${OUT:?}"/*.png "${OUT:?}/script.txt"
	{ FAKESTEAM_DIR="$NET" FAKESTEAM_ID="$ID" FAKESTEAM_NAME="$NAME" FAKESTEAM_LAG="${LAG:-0}" FAKESTEAM_JITTER="${JITTER:-0}" FAKESTEAM_LOSS="${LOSS:-0}" FAKESTEAM_INIT="${!I:-}" \
		timeout ${LIMIT:-100} "$GAME/HookLineSaturn/Binaries/Win64/HookLineSaturn-Win64-Shipping.exe" "/Game/Sat/Maps/Space?title" -RenderOffScreen -ResX=1600 -ResY=900 -windowed -unattended -nosplash \
		-saveddirsuffix="TestSteam$ID" "-satscript=$ROOT/Tools/scripts/$SCRIPT.txt" "-satout=$OUT" > /dev/null 2>&1; echo "exit $?" >> "$OUT/script.txt"; head -${LINES_MAX:-60} "$OUT/script.txt" | cut -c1-300 | sed "s/^/$NAME: /"; } &
done
wait
