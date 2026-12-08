#!/usr/bin/env bash
# Run adsb-radar in a window on a desktop (macOS/Linux) with synthetic aircraft.
# Usage: scripts/run-desktop.sh [build-dir]   (default: build)
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
build="${1:-$root/build}"
json="${TMPDIR:-/tmp}/adsb-radar-fake.json"

[ -x "$build/adsb-radar" ] || { echo "no $build/adsb-radar - build first (see README)" >&2; exit 1; }

sed -E \
    -e "s|^local_json *=.*|local_json = $json|" \
    -e 's|^width *=.*|width = 800|' \
    -e 's|^height *=.*|height = 480|' \
    -e 's|^fullscreen *=.*|fullscreen = false|' \
    -e 's|^video_driver *=.*|video_driver =|' \
    "$root/adsb-radar.ini" > "$build/adsb-radar-desktop.ini"

python3 "$root/tools/fake_aircraft.py" --out "$json" &
feeder=$!
trap 'kill $feeder 2>/dev/null' EXIT
sleep 1

cd "$root"   # map and font paths in the ini are relative to the repo root
"$build/adsb-radar" "$build/adsb-radar-desktop.ini"
