// One look into the cube of the surroundings (pre-exposed radiance, distance to its centre in alpha) along a ray that does not
// start at its centre: three or four reads. Wrong at jumps in depth inside the room. Needs lighting.glsl.
#ifndef D3_CUBE_QUICK_GLSL
#define D3_CUBE_QUICK_GLSL
vec3 cubeQuick(samplerCube cube, vec3 centre, vec3 P, vec3 d, float lod) {
    vec3 r = P - centre, q;
    vec4 t;
    if (insideRoom(P)) {
        q = r + d * wallAhead(P, d);
        t = textureLod(cube, q, lod);
        if (t.a > 1.05 * length(q)) {  // no wall there: an opening, its side or what lies outside
            q += d * kWallDepth / max(abs(d.z), 0.3);
            t = textureLod(cube, q, lod);
            return t.a > 1.05 * length(q) ? textureLod(cube, d, lod).rgb : t.rgb;
        }
    } else {
        t = textureLod(cube, d, lod);
    }
    // The point at the distance just read, twice.
    float b = dot(r, d), c = dot(r, r);
    for (int i = 0; i < 2; ++i) t = textureLod(cube, r + d * max(sqrt(max(b * b - c + t.a * t.a, 0.0)) - b, 0.0), lod);
    return t.rgb;
}
#endif
