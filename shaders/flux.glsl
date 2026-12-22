// Indirect light from a volume (d3graphics/include/d3/graphics/indirect_volume.h), used by shaders built with D3_FLUX.
// It takes the binding of the one-bounce sun picture: the two are never used together, and the layout stays at 16 samplers.
#ifndef D3_FLUX_GLSL
#define D3_FLUX_GLSL
layout(set = 1, binding = 2) uniform sampler3D uFlux;

vec3 fluxSide(int l, int side, vec3 cell) {
    float n = F.fluxInfo.x;
    vec3 q = clamp(cell, vec3(0.5), vec3(n - 0.5)) + vec3(side >> 1, side & 1, l) * n;  // never across a seam
    return textureLod(uFlux, q / vec3(3.0 * n, 2.0 * n, n * F.fluxInfo.y), 0.0).rgb;
}
vec3 fluxLevelAt(int l, vec3 P, vec3 N) {
    // One cell off the surface, so that a thin wall does not let the other side's light in.
    vec3 c = P + N * F.fluxLevel[l].w, w = N * N;
    // Near a corner that is not enough: the filter reaches through the wall next to it. In the room keep a cell
    // away from all its walls (Flux on the CPU asks its faces instead; the texture has no room for them).
    if (insideRoom(P)) {
        vec3 lo = F.roomMin.xyz + F.fluxLevel[l].w, hi = F.roomMax.xyz - F.fluxLevel[l].w;
        c = clamp(c, min(lo, hi), max(lo, hi));
    }
    c = (c - F.fluxLevel[l].xyz) / F.fluxLevel[l].w;
    return w.x * fluxSide(l, N.x >= 0.0 ? 0 : 1, c) + w.y * fluxSide(l, N.y >= 0.0 ? 2 : 3, c) + w.z * fluxSide(l, N.z >= 0.0 ? 4 : 5, c);
}
// Illuminance (lux) on a surface at P facing N; a: 1 inside the volume, fading to 0 at its outer edge.
// Three reads, six where two levels are blended.
vec4 fluxIrradiance(vec3 P, vec3 N) {
    int levels = int(F.fluxInfo.y + 0.5);
    for (int l = 0; l < levels; ++l) {
        vec3 q = (P - F.fluxLevel[l].xyz) / F.fluxLevel[l].w, m = min(q, F.fluxInfo.x - q);
        float edge = min(m.x, min(m.y, m.z)) - 1.5;  // cells to the edge
        if (edge <= 0.0) continue;
        vec3 e = fluxLevelAt(l, P, N);
        float w = min(edge / 4.0, 1.0);
        if (w >= 1.0) return vec4(e * F.fluxInfo.z, 1.0);
        if (l + 1 == levels) return vec4(e * F.fluxInfo.z, w);
        return vec4(mix(fluxLevelAt(l + 1, P, N), e, w) * F.fluxInfo.z, 1.0);
    }
    return vec4(0.0);
}
#endif
