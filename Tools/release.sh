#!/usr/bin/env bash
# Make the folder and the zip that players get, from the package in dist/Shipping. Usage: Tools/release.sh
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
FROM="$ROOT/dist/Shipping/Windows"
NAME="Hook Line and Saturn"
VERSION="$(sed -n 's/^ProjectVersion=//p' "$ROOT/Config/DefaultGame.ini" | tr -d '\r')"
STEAM="$(sed -n 's/^SteamDevAppId=//p' "$ROOT/Config/DefaultEngine.ini" | tr -d '\r')"
[ -f "$FROM/HookLineSaturn/Binaries/Win64/HookLineSaturn-Win64-Shipping.exe" ] || { echo "No package yet: run Tools/package.sh Shipping first"; exit 1; }
STAGE="${STAGE:-$ROOT/dist}"                    # STAGE=<folder> puts both somewhere else, for when the game in dist is running
OUT="$STAGE/$NAME"; ZIP="$STAGE/HookLineAndSaturn-$VERSION-Windows.zip"
rm -rf "${OUT:?}" "${ZIP:?}"
mkdir -p "$OUT/licenses"
# everything but what the build leaves for developers, and what running it here may have left behind
(cd "$FROM" && tar cf - --exclude='./HookLineSaturn/Saved' --exclude='./Engine/Saved' --exclude='./Manifest_*' --exclude='*.pdb' --exclude='*/vc_redist.arm64.exe' .) | (cd "$OUT" && tar xf -)
sed 's/\r$//; s/$/\r/' "$ROOT/Docs/PLAYERS.txt" > "$OUT/READ ME.txt"
cp "$ROOT"/Docs/licenses/*.txt "$OUT/licenses/"
[ -f "$OUT/NOTICES.txt" ] && mv "$OUT/NOTICES.txt" "$OUT/licenses/other notices.txt"
# Steam looks for its number next to the program
printf '%s' "$STEAM" > "$OUT/HookLineSaturn/Binaries/Win64/steam_appid.txt"
# Unreal writes the folder it is installed in into the program, and with it the name of whoever built this. Same length, so nothing moves.
EXE="$OUT/HookLineSaturn/Binaries/Win64/HookLineSaturn-Win64-Shipping.exe"
ME="$(basename "$USERPROFILE")"; export NAMES="$ME"$'\n'"$(whoami | sed 's/.*[\\+]//')"$'\n'"$(hostname)"; SIZE=$(stat -c %s "$EXE")
perl -0777 -pi -e 'BEGIN { binmode STDOUT; $me = shift } s/([\\\/]users[\\\/])\Q$me\E(?=[\\\/])/$1 . ("x" x length $me)/gei' "$ME" "$EXE"
[ "$(stat -c %s "$EXE")" = "$SIZE" ] || { echo "The program changed its size, something went wrong"; exit 1; }
# nothing that names a person or a computer may be in there, in plain or in wide letters
(cd "$OUT" && find . -type f -print0 | xargs -0 perl -0777 -ne '
	BEGIN { @w = grep { length > 3 } split(/\n/, $ENV{NAMES}) }
	for my $w (@w) { my $wide = join("\0", split(//, $w)); print "still names $w: $ARGV\n" if /\Q$w\E/i || /\Q$wide\E/i }')
(cd "$STAGE" && powershell.exe -NoProfile -Command "Add-Type -AssemblyName System.IO.Compression.FileSystem; [IO.Compression.ZipFile]::CreateFromDirectory('$(cygpath -w "$OUT")', '$(cygpath -w "$ZIP")', 'Optimal', \$true)") || exit 1
du -sh "$OUT" "$ZIP" | sed "s|$ROOT/||"
exit 0
