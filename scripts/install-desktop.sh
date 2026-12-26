#!/bin/sh
# Adds a menu entry for the unpacked game (current user only).
set -e
DIR=$(cd "$(dirname "$0")" && pwd)
OUT="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
mkdir -p "$OUT"
sed "s|@DIR@|$DIR|g" "$DIR/torqueline.desktop" > "$OUT/torqueline.desktop"
echo "Menüeintrag angelegt: $OUT/torqueline.desktop"
