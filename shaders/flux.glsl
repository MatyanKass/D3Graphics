// Indirect light from a volume (d3graphics/include/d3/graphics/indirect_volume.h), used by shaders built with D3_FLUX.
// It takes the binding of the one-bounce sun picture: the two are never used together, and the layout stays at 16 samplers.
#ifndef D3_FLUX_GLSL
#define D3_FLUX_GLSL
layout(set = 1, binding = 2) uniform sampler3D uFlux;

vec3 fluxSide(int l, int side, vec3 cell) {
    float n = F.fluxInfo.x;
    vec3 q = cell + vec3(side >> 1, side & 1, l) * n;
    return textureLod(uFlux, q / vec3(3.0 * n, 2.0 * n, n * (F.fluxInfo.y + 1.0)), 0.0).rgb;
}
// Ways from the centre of a cell to the nearest surface towards its neighbours, + and - side; in cells, above 1: none.
void fluxWalls(int l, vec3 cell, out vec3 plus, out vec3 minus) {
    ivec3 at = ivec3(cell) + ivec3(l % 3, l / 3, int(F.fluxInfo.y + 0.5)) * int(F.fluxInfo.x);
    vec3 v = floor(texelFetch(uFlux, at, 0).rgb * 16.0 + 0.5);
    minus = floor(v / 22.0);
    plus = (v - 22.0 * minus) * 0.05;
    minus *= 0.05;
}
// Irradiance from the sides that the direction D faces, at a place in cells. One read for an axis, up to three.
vec3 fluxFacing(int l, vec3 c, vec3 D) {
    vec3 w = max(D * D - 0.004, 0.0), e = vec3(0.0);
    w /= w.x + w.y + w.z;
    if (w.x > 0.0) e += w.x * fluxSide(l, D.x >= 0.0 ? 0 : 1, c);
    if (w.y > 0.0) e += w.y * fluxSide(l, D.y >= 0.0 ? 2 : 3, c);
    if (w.z > 0.0) e += w.z * fluxSide(l, D.z >= 0.0 ? 4 : 5, c);
    return e;
}
// Where to read the light of a surface at P facing N, in cells.
vec3 fluxPlace(int l, vec3 P, vec3 N, vec3 V) {
    float n = F.fluxInfo.x;
    vec3 lo = vec3(1.01), hi = vec3(n - 1.01), an = abs(N), plus, minus;
    // The first cell whose centre lies in front of the surface: half a cell off, the nearest one. Light is exact there; a cell
    // further out it is only estimated from a coarse lattice (seen as blotches on even walls). A little towards the eye: what
    // it sees is on this side of every wall, even in the last millimetres before a corner.
    vec3 q = clamp((P - F.fluxLevel[l].xyz) / F.fluxLevel[l].w + 0.5 * N + 0.05 * V, lo, hi);
    vec3 c = floor(q), f = q - c - 0.5;
    fluxWalls(l, c, plus, minus);
    // Beside a corner that centre may be behind the next wall: then the cell on this side of it.
    vec3 way = mix(minus, plus, step(0.0, f));
    vec3 beyond = step(way, abs(f)) * step(an, vec3(0.7));
    if (all(lessThan(max(plus, minus), vec3(1.02))) && beyond.x + beyond.y + beyond.z < 0.5) {
        q = clamp(q + 0.5 * N, lo, hi);  // inside of something round or slanted
        c = floor(q);
        f = q - c - 0.5;
        fluxWalls(l, c, plus, minus);
    } else if (beyond.x + beyond.y + beyond.z > 0.5) {
        c += beyond * sign(f);
        f = q - c - 0.5;
        fluxWalls(l, c, plus, minus);
    }
    // From its centre towards the neighbours, along flat walls only sideways, and never through a surface.
    f -= N * (dot(f, N) * smoothstep(0.9, 0.99, max(an.x, max(an.y, an.z))));
    f = clamp(f, -0.5, 0.5) * step(vec3(1.02), mix(minus, plus, step(0.0, f)));
    return c + 0.5 + f;
}
// Light on a surface at P facing N, seen from the direction V, in lux: from all around (diffuse) and on something that faces
// R, for gloss. Returns 1 inside the volume, fading to 0 at its outer edge.
float fluxLight(vec3 P, vec3 N, vec3 V, vec3 R, bool gloss, out vec3 diffuse, out vec3 glossy) {
    int levels = int(F.fluxInfo.y + 0.5);
    diffuse = glossy = vec3(0.0);
    for (int l = 0; l < levels; ++l) {
        vec3 q = (P - F.fluxLevel[l].xyz) / F.fluxLevel[l].w, m = min(q, F.fluxInfo.x - q);
        float edge = min(m.x, min(m.y, m.z)) - 1.5;  // cells to the edge
        if (edge <= 0.0) continue;
        float w = min(edge / 4.0, 1.0);
        vec3 c = fluxPlace(l, P, N, V);
        diffuse = fluxFacing(l, c, N);
        if (gloss) glossy = fluxFacing(l, c, R);
        if (w < 1.0 && l + 1 < levels) {
            c = fluxPlace(l + 1, P, N, V);
            diffuse = mix(fluxFacing(l + 1, c, N), diffuse, w);
            if (gloss) glossy = mix(fluxFacing(l + 1, c, R), glossy, w);
            w = 1.0;
        }
        diffuse *= F.fluxInfo.z;
        glossy *= F.fluxInfo.z;
        return w;
    }
    return 0.0;
}
#endif
