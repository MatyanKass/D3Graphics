#version 450
#extension GL_GOOGLE_include_directive : require
// Stochastic transparency for alpha-masked materials in depth-only passes (prepass,
// sun and lamp shadow maps): keep a fragment with probability = opacity. The threshold
// changes every frame, so TAA (and PCF in the shadow maps) turn it into true partial
// coverage: sheer fabric looks see-through and casts a partial, coloured-by-nothing shadow.
#include "common.glsl"
#include "materials.glsl"

layout(location = 2) in vec2 vUv;
layout(location = 3) flat in uint vMaterial;

void main() {
    if (materialOpacity(vMaterial, vUv) <= ignT(gl_FragCoord.xy)) discard;
}
