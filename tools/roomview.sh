#!/usr/bin/env bash
# Render the whole replica room (all models) against the prebuilt engine.
#   tools/roomview.sh <out.png> [extra d3_showcase args]
# Examples:
#   tools/roomview.sh /tmp/x/room.png --cam 0.4,1.55,0.5,35,-12 --time 21 --lamp 1
#   tools/roomview.sh /tmp/x/desk.png --cam 3.2,1.3,1.4,90,-25 --size 1280x720
# Room frame: x 0..4.40 (desk wall at x = 4.40), z 0..3.20 (window wall at z = 3.20,
# door wall at z = 0), y up. yaw 0 looks towards +Z (window), yaw 90 towards +X (desk).
# Model objects are cached in $TMPDIR/d3room and rebuilt when their source changes.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PRE="${D3_PREBUILT:-$ROOT/build-prebuilt}"
OUT="$1"; shift
WORK="${TMPDIR:-/tmp}/d3room"
mkdir -p "$WORK/obj"
CXX="${CXX:-g++}"
INC=(-I"$ROOT/d3core/include" -I"$ROOT/d3graphics/include" -I"$ROOT/d3physics/include" -I"$ROOT/third_party/vma" -I"$ROOT/third_party/imgui"
     -I"$ROOT/apps/showcase" -I"$ROOT/apps/showcase/models")
for src in "$ROOT"/apps/showcase/models/*.cpp; do
  id="$(basename "$src" .cpp)"
  [ "$id" = model ] && continue
  obj="$WORK/obj/$id.o"
  if [ ! -f "$obj" ] || [ "$src" -nt "$obj" ] || [ "$ROOT/apps/showcase/models/model.h" -nt "$obj" ]; then
    "$CXX" -std=c++20 -O2 -w "${INC[@]}" -c "$src" -o "$obj.tmp" && mv "$obj.tmp" "$obj"
  fi
done
# drop objects of deleted models
for obj in "$WORK"/obj/*.o; do
  [ -f "$ROOT/apps/showcase/models/$(basename "$obj" .o).cpp" ] || rm -f "$obj"
done
"$CXX" -o "$WORK/viewer.$$" "$PRE"/obj/*.o "$WORK"/obj/*.o "$PRE/libd3graphics.a" "$PRE/libd3physics.a" "$PRE/libimgui.a" -lvulkan -lpthread
VK_ICD_FILENAMES="${VK_ICD_FILENAMES:-/opt/lavapipe/lvp_icd.json}" \
  "$WORK/viewer.$$" --headless "$OUT" --size 1280x720 --frames 24 "$@"
rm -f "$WORK/viewer.$$"
