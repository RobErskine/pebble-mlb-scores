#!/usr/bin/env bash
# Regenerate the app icon, clean build, wipe persist, fresh boot+install, then
# open the launcher to show the icon.
set -uo pipefail
cd "$(dirname "$0")/.."

echo "=== regenerate app icon ==="
python3 scripts/make_icon.py

echo "=== clean build ==="
pebble clean
pebble build || { echo "BUILD FAILED"; exit 1; }
ls -la build/*.pbw | tail -1

echo "=== kill + wipe persist ==="
pkill -9 -f qemu-pebble 2>/dev/null || true
pkill -9 -f pypkjs 2>/dev/null || true
sleep 2
rm -rf "$HOME/Library/Application Support/Pebble SDK/4.9.169/emery"

echo "=== fresh boot + install ==="
( pebble install --emulator emery >/tmp/mlb_install.log 2>&1 ) &
sleep 50
grep -Ei "succeeded|failed" /tmp/mlb_install.log || echo "(no status)"

echo "=== open the app launcher to show the icon ==="
pebble emu-button click back --emulator emery >/dev/null 2>&1; sleep 2
pebble emu-button click select --emulator emery >/dev/null 2>&1; sleep 2
pebble screenshot --no-open --emulator emery scripts/shot_launcher.png 2>&1 | tail -1
echo "done"
