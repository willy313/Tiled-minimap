#!/bin/bash
# Compiles the real extension/*.cpp against the DarkEdif mock (tests/mock) and runs tests/test_extension.cpp.
set -e
cd "$(dirname "$0")/.."
CXX=${CXX:-clang++}; CC=${CC:-clang}
OUT=${TMPDIR:-/tmp}/minimap_ext_build; rm -rf "$OUT"; mkdir -p "$OUT/src"
python3 tests/gen_data.py
cp extension/{Extension.hpp,Extension.cpp,Actions.cpp,Conditions.cpp,Expressions.cpp,LinkIds.hpp,MarkerSlots.hpp,Picture.hpp} tests/mock/{Common.hpp,DarkEdif.hpp,Platform.cpp} "$OUT/src/"
ln -s "$PWD/core" "$OUT/src/core"
sed -i "s/#ifdef _WIN32/#if 1/" "$OUT/src/Extension.cpp" "$OUT/src/Extension.hpp"   # use the Windows constructor
FLAGS="-std=c++17 -O1 -g -Wall -Wextra -Wno-unused-parameter -Wno-reorder-ctor -DFUSION_INTERNAL_ACCESS -I$OUT/src"
for f in Extension Actions Conditions Expressions Platform; do $CXX $FLAGS -c "$OUT/src/$f.cpp" -o "$OUT/$f.o"; done
for f in core/*.cpp; do $CXX -std=c++17 -O1 -c "$f" -o "$OUT/core_$(basename "$f" .cpp).o"; done
$CXX -std=c++17 -O1 -c third_party/pugixml/pugixml.cpp -o "$OUT/pugixml.o"
$CC -O1 -w -c third_party/miniz/miniz.c -o "$OUT/miniz.o"
$CXX $FLAGS -c tests/test_extension.cpp -o "$OUT/test_extension.o"
$CXX "$OUT"/*.o -o "$OUT/test_extension"
cd tests && "$OUT/test_extension"
