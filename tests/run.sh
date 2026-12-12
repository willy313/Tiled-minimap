#!/bin/bash
# Builds and runs the core tests. Usage: tests/run.sh
set -e
cd "$(dirname "$0")/.."
CXX=${CXX:-clang++}; CC=${CC:-clang}
OUT=${TMPDIR:-/tmp}/minimap_core_build; mkdir -p "$OUT"
python3 tests/gen_data.py
FLAGS="-std=c++17 -O1 -Wall -Wextra -g"
for f in core/*.cpp; do $CXX $FLAGS -c "$f" -o "$OUT/$(basename "$f" .cpp).o"; done
$CXX -std=c++17 -O1 -c third_party/pugixml/pugixml.cpp -o "$OUT/pugixml.o"
$CC -O1 -w -c third_party/miniz/miniz.c -o "$OUT/miniz.o"
$CXX $FLAGS -c tests/test_core.cpp -o "$OUT/test_core.o"
$CXX "$OUT"/*.o -o "$OUT/test_core"
cd tests && "$OUT/test_core"
