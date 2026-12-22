#!/usr/bin/env bash
# Build ONE model file against the prebuilt engine and render it.
#   tools/modelview.sh <model_id> <out.png> [extra d3_showcase args]
# Examples:
#   tools/modelview.sh kids_desk /tmp/x/desk.png                  # 4-view sheet
#   tools/modelview.sh kids_desk /tmp/x/close.png --cam 4.6,0.9,4.3,-110,-20 --size 1280x720
#   (the studio model stands at (4, 0, 4) with its front towards +X; yaw/pitch in degrees,
#    yaw 0 looks towards +Z, yaw -90 looks towards -X)
# Needs the prebuilt engine: tools/prebuild.sh (run once by the coordinator).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PRE="${D3_PREBUILT:-$ROOT/build-prebuilt}"
ID="$1"; OUT="$2"; shift 2
SRC="$ROOT/apps/showcase/models/$ID.cpp"
[ -f "$SRC" ] || { echo "no such model file: $SRC" >&2; exit 2; }
WORK="${TMPDIR:-/tmp}/d3mv-$ID"
mkdir -p "$WORK"
CXX="${CXX:-g++}"
INC=(-I"$ROOT/d3core/include" -I"$ROOT/d3graphics/include" -I"$ROOT/d3physics/include" -I"$ROOT/third_party/vma" -I"$ROOT/third_party/imgui"
     -I"$ROOT/apps/showcase" -I"$ROOT/apps/showcase/models")
"$CXX" -std=c++20 -O2 -Wall -Wextra -Wno-missing-field-initializers "${INC[@]}" -c "$SRC" -o "$WORK/$ID.o"
"$CXX" -o "$WORK/viewer" "$PRE"/obj/*.o "$WORK/$ID.o" "$PRE/libd3graphics.a" "$PRE/libd3physics.a" "$PRE/libimgui.a" -lvulkan -lpthread
VK_ICD_FILENAMES="${VK_ICD_FILENAMES:-/opt/lavapipe/lvp_icd.json}" \
  "$WORK/viewer" --headless "$OUT" --model "$ID" --size 960x540 --frames 24 "$@"
