#!/usr/bin/env bash
# Linux build. Usage: scripts/build.sh [--test] [--package] [--debug] [--asan]
set -euo pipefail
cd "$(dirname "$0")/.."
TYPE=Release; TEST=0; PACK=0; EXTRA=()
for a in "$@"; do
  case "$a" in
    --test) TEST=1 ;;
    --package) PACK=1 ;;
    --debug) TYPE=Debug ;;
    --asan) TYPE=RelWithDebInfo; EXTRA+=(-DTL_ASAN=ON) ;;
    *) echo "Unbekannte Option: $a" >&2; exit 2 ;;
  esac
done
command -v ninja >/dev/null && EXTRA+=(-G Ninja)
cmake -S . -B build -DCMAKE_BUILD_TYPE=$TYPE "${EXTRA[@]}"
if [ -f build/build.ninja ]; then cmake --build build -- -k 0; else cmake --build build -j "$(nproc)"; fi
[ $TEST = 1 ] && ctest --test-dir build --output-on-failure -j "$(nproc)"
if [ $PACK = 1 ]; then (cd build && cpack -B ../dist); rm -rf dist/_CPack_Packages; ls -lh dist; fi
echo "Fertig: build/torqueline"
