#!/usr/bin/env bash
# Build, cook and stage the game for friends. Usage: Tools/package.sh [Shipping|Development]
# The result ends up in dist/<configuration>/Windows
UE="${UE_ROOT:-$(cygpath -m "$HOME")/Epic Games/UE_5.9}"
ROOT="$(cd "$(dirname "$0")/.." && pwd -W)"
CONF="${1:-Shipping}"
LOG="$ROOT/Saved/package_$CONF.log"; mkdir -p "$ROOT/Saved" "$ROOT/dist"
START=$(date +%s)
"$UE/Engine/Build/BatchFiles/RunUAT.bat" BuildCookRun "-project=$ROOT/HookLineSaturn.uproject" -noP4 -utf8output -unattended -nosplash \
	-platform=Win64 -clientconfig=$CONF -build -cook -stage -pak -iostore -compressed -prereqs -nodebuginfo -package \
	-archive "-archivedirectory=$ROOT/dist/$CONF" $SKIP > "$LOG" 2>&1
CODE=$?
grep -E "Error:|ERROR|error [A-Z]+[0-9]+|BUILD (SUCCESSFUL|FAILED)|AutomationTool exiting" "$LOG" | sort -u | head -40 | cut -c1-260
echo "exit $CODE after $(( $(date +%s) - START )) s"
exit $CODE
