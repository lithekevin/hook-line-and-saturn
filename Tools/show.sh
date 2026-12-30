#!/usr/bin/env bash
# Shows what Tools/fast.sh found out. Usage: Tools/show.sh file [every nth line] [width]
awk -v n="${2:-2}" '/^#####/ {print; i = 0} /^W |STUCK/ {if (++i % n == 0 || /STUCK/) print} /WHOPPER|kept|exit|Error|Ensure|Fatal/ && !/^W / {print}' "$1" | sed -E 's/ frenzies.*//; s/ machines//; s/side mass +[0-9]+% \| //; s/kept .*Runs/kept/' | cut -c1-"${3:-200}"
