#!/usr/bin/env bash
# Import Art/ into Content/. Usage: Tools/import.sh ["-only=mat,mesh -force"]
UE="${UE_ROOT:-$(cygpath -m "$HOME")/Epic Games/UE_5.9}"
ROOT="$(cd "$(dirname "$0")/.." && pwd -W)"
START=$(date +%s)
"$UE/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "$ROOT/HookLineSaturn.uproject" -run=SatImport $1 -unattended -nopause -nosplash -nosteam -NoLogTimes "-abslog=$ROOT/Saved/import.log" > /dev/null 2>&1
CODE=$?
grep -E "LogSatImport|Error:|error X|Failed to compile Material|LogMaterial: Warning|Fatal" "$ROOT/Saved/import.log" | grep -v "^LogSatImport: Display: \(mesh\|texture\|sound\)" | sort -u | head -40
echo "exit $CODE after $(( $(date +%s) - START )) s"
