#!/usr/bin/env bash
# Compares the files this repository shares with esphome-tankwise-knob (the list and the
# reasons are in docs/shared-code.md) and says which ones differ.
#
#   dev/compare-shared.sh [path to esphome-tankwise-knob]    default: ../esphome-tankwise-knob
#
# Local tool: it needs both repositories side by side, so it is not part of the workflow.
# Exit status: 0 if every pair is identical, 1 if any differs, 2 if the other repository or
# one of the files is missing.

set -u
here="$(cd "$(dirname "$0")/.." && pwd)"
other="${1:-$here/../esphome-tankwise-knob}"

if [ ! -d "$other" ]; then
  echo "Not found: $other" >&2
  exit 2
fi

# "file here:file there"
pairs="
dial/twd_core.h:knob/twd_core.h
dial/twd_render.h:knob/twd_render.h
dial/twd_esphome.h:knob/twd_esphome.h
dial/twd_plan.h:knob/twd_plan.h
packages/tankwise.yaml:packages/tankwise.yaml
packages/appointment.yaml:packages/appointment.yaml
packages/water_meter.yaml:packages/water_meter.yaml
packages/none.yaml:packages/none.yaml
fonts/BarlowSemiCondensed-Bold.ttf:fonts/BarlowSemiCondensed-Bold.ttf
fonts/BarlowSemiCondensed-Medium.ttf:fonts/BarlowSemiCondensed-Medium.ttf
fonts/BarlowSemiCondensed-SemiBold.ttf:fonts/BarlowSemiCondensed-SemiBold.ttf
fonts/OFL.txt:fonts/OFL.txt
LICENSE:LICENSE
"

same=0
different=0
missing=0
for pair in $pairs; do
  mine="${pair%%:*}"
  theirs="${pair##*:}"
  if [ ! -f "$here/$mine" ] || [ ! -f "$other/$theirs" ]; then
    echo "MISSING    $mine  <->  $theirs"
    missing=$((missing + 1))
  elif cmp -s "$here/$mine" "$other/$theirs"; then
    echo "identical  $mine"
    same=$((same + 1))
  else
    lines="$(diff "$here/$mine" "$other/$theirs" | grep -c '^[<>]')"
    echo "DIFFERENT  $mine  <->  $theirs  ($lines lines)"
    different=$((different + 1))
  fi
done

echo
echo "$same identical, $different different, $missing missing"
echo "To see one: diff $here/<file here> $other/<file there>"
[ "$missing" -gt 0 ] && exit 2
[ "$different" -gt 0 ] && exit 1
exit 0
