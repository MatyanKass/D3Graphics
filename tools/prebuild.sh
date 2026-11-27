#!/usr/bin/env bash
# Builds the engine once (headless desktop, no models) into build-prebuilt/ so model
# authors can compile a single model file in seconds (tools/modelview.sh).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PRE="${D3_PREBUILT:-$ROOT/build-prebuilt}"
cmake -S "$ROOT" -B "$PRE/cmake" -DCMAKE_BUILD_TYPE=Release -DD3_BUILD_TESTS=OFF >/dev/null
cmake --build "$PRE/cmake" -j"$(nproc)" --target d3graphics d3physics imgui showcase_core >/dev/null
mkdir -p "$PRE/obj"
rm -f "$PRE"/obj/*.o
cp "$PRE/cmake/libd3graphics.a" "$PRE/cmake/libd3physics.a" "$PRE/cmake/libimgui.a" "$PRE/"
for f in showcase.cpp room.cpp models/model.cpp; do
  cp "$PRE/cmake/CMakeFiles/showcase_core.dir/apps/showcase/$f.o" "$PRE/obj/$(basename "$f").o"
done
# main without GLFW so the viewer links with Vulkan only
CXX="${CXX:-g++}"
"$CXX" -std=c++20 -O2 -DD3_HEADLESS_ONLY -I"$ROOT/d3core/include" -I"$ROOT/d3graphics/include" -I"$ROOT/d3physics/include" -I"$ROOT/third_party/vma" \
  -I"$ROOT/third_party/imgui" -I"$ROOT/third_party/stb" -I"$ROOT/apps/showcase" -c "$ROOT/apps/showcase/desktop/main.cpp" \
  -o "$PRE/obj/main.o"
echo "prebuilt engine in $PRE"
