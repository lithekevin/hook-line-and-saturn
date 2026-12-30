#!/usr/bin/env bash
# Compile the game. Usage: Tools/build.sh [editor|game] [Development|Shipping]
UE="${UE_ROOT:-$(cygpath -m "$HOME")/Epic Games/UE_5.9}"
ROOT="$(cd "$(dirname "$0")/.." && pwd -W)"
WHAT="${1:-editor}"; CONF="${2:-Development}"
[ "$WHAT" = "game" ] && TARGET=HookLineSaturn || TARGET=HookLineSaturnEditor
LOG="$ROOT/Saved/build_$TARGET.log"; mkdir -p "$ROOT/Saved"
START=$(date +%s)
"$UE/Engine/Build/BatchFiles/Build.bat" $TARGET Win64 $CONF "-Project=$ROOT/HookLineSaturn.uproject" -WaitMutex -NoHotReloadFromIDE > "$LOG" 2>&1
CODE=$?
grep -E "error [A-Z]*[0-9]+|error:|Error:|fatal error|warning C|warning:|LNK[0-9]+|Unable to|Unhandled" "$LOG" | sed -E 's#[A-Z]:[^ ]*[\\/]hook-line-and-saturn[\\/]Source[\\/]##' | sort -u | head -${LINES_MAX:-60}
echo "exit $CODE after $(( $(date +%s) - START )) s"
exit $CODE
