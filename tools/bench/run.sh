#!/bin/bash
# Builds and runs the drawing benchmark (bench.cpp) on a generated world: 64 maps of 400 x 400 tiles by default, about
# 10 million tiles. Usage: tools/bench/run.sh [MAPS WIDTH HEIGHT]
set -e
cd "$(dirname "$0")/../.."
N=${1:-64}; W=${2:-400}; H=${3:-400}
OUT=${TMPDIR:-/tmp}/minimap_bench; WORLD="$OUT/world_${N}_${W}_${H}"; mkdir -p "$OUT/obj"
[ -f "$WORLD/big.world" ] || python3 tools/bench/make_world.py "$N" "$W" "$H" "$WORLD"
CXX=${CXX:-clang++}; CC=${CC:-clang}
for f in core/*.cpp; do $CXX -std=c++17 -O2 -DNDEBUG -c "$f" -o "$OUT/obj/$(basename "$f" .cpp).o"; done
$CXX -std=c++17 -O2 -c third_party/pugixml/pugixml.cpp -o "$OUT/obj/pugixml.o"
$CC -O2 -w -c third_party/miniz/miniz.c -o "$OUT/obj/miniz.o"
$CXX -std=c++17 -O2 -DNDEBUG -I. -c tools/bench/bench.cpp -o "$OUT/obj/bench.o"
$CXX "$OUT"/obj/*.o -o "$OUT/bench"
"$OUT/bench" "$WORLD/big.world"
