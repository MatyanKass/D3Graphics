// Material table and seeded procedural patterns. Must match MaterialGPU in scene.h.
#ifndef D3_MATERIALS_GLSL
#define D3_MATERIALS_GLSL

struct Material {
    vec4 albedoRough;   // rgb linear albedo, a perceptual roughness
    vec4 params;        // x metallic, y pattern id, z pattern scale (1/m), w seed
    vec4 emission;      // rgb cd/m2, w unused
    vec4 tint;          // rgb secondary color for patterns, w variation amount
    vec4 tex;           // x albedo layer (-1 none), y normal layer (-1 none), z,w UV scale
    vec4 extra;         // x diffuse transmission, y IOR, z Abbe number, w flags (bit 0 thin sheet)
    vec4 glass;         // rgb absorption of the solid (1/m), w unused
};

layout(std430, set = 0, binding = 3) readonly buffer Materials { Material mats[]; };
layout(set = 0, binding = 7) uniform sampler2DArray uAlbedoTex;   // sRGB albedo + linear roughness
layout(set = 0, binding = 8) uniform sampler2DArray uNormalTex;   // tangent-space normal xy

const uint PAT_PLAIN = 0u;
const uint PAT_PLANKS = 1u;    // wood-look floor tiles
const uint PAT_PAINT = 2u;     // painted plaster
const uint PAT_FABRIC = 3u;    // woven textile
const uint PAT_WOODGRAIN = 4u; // solid wood furniture
const uint PAT_GROUND = 5u;    // outdoor ground
const uint PAT_FACADE = 6u;    // building facade with windows

float hash13(vec3 p) {
    p = fract(p * 0.1031);
    p += dot(p, p.zyx + 31.32);
    return fract((p.x + p.y) * p.z);
}
float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}
// Value noise in x, its slope in yzw. The eight corners share what depends on one axis only: the same numbers as hash13 at
// every corner, for half the arithmetic.
float cornerHash(vec3 p) {
    p += dot(p, p.zyx + 31.32);
    return fract((p.x + p.y) * p.z);
}
vec4 vnoiseSlope(vec3 p) {
    vec3 i = floor(p), f = p - i;
    vec3 u = f * f * (3.0 - 2.0 * f), du = 6.0 * f * (1.0 - f);
    vec3 a = fract(i * 0.1031), b = fract((i + 1.0) * 0.1031);
    vec4 z0 = vec4(cornerHash(a), cornerHash(vec3(b.x, a.yz)), cornerHash(vec3(a.x, b.y, a.z)), cornerHash(vec3(b.xy, a.z)));
    vec4 z1 = vec4(cornerHash(vec3(a.xy, b.z)), cornerHash(vec3(b.x, a.y, b.z)), cornerHash(vec3(a.x, b.yz)), cornerHash(b));
    vec4 m = mix(z0, z1, u.z), d = z1 - z0;
    vec2 x = mix(m.xz, m.yw, u.x), e = mix(d.xz, d.yw, u.x);
    return vec4(mix(x.x, x.y, u.y), du * vec3(mix(m.y - m.x, m.w - m.z, u.y), x.y - x.x, mix(e.x, e.y, u.y)));
}
float vnoise(vec3 p) { return vnoiseSlope(p).x; }
// Four octaves. perPixel: cells of the first octave under one pixel. An octave whose cells are smaller than two pixels fades
// to its mean and is not computed: it could only flicker.
float fbm(vec3 p, float perPixel) {
    float s = 0.46875, a = 0.5;
    for (int i = 0; i < 4 && perPixel < 1.0; ++i) {
        s += a * (vnoise(p) - 0.5) * min(1.0 / max(perPixel, 1e-6) - 1.0, 1.0);
        p = p * 2.03 + 17.1; a *= 0.5; perPixel *= 2.03;
    }
    return s;
}
// Width of a pixel (m) at P, for a surface that faces the eye.
float pixelWidth(vec3 P) {
    return distance(P, F.camPos.xyz) * 2.0 * F.screen.w / length(vec3(F.viewProj[0][1], F.viewProj[1][1], F.viewProj[2][1]));
}

// Normal mapping without stored tangents: cotangent frame from screen derivatives
// (Schueler 2013). Only valid in fragment shaders with derivatives.
vec3 perturbNormal(vec3 N, vec3 P, vec2 uv, vec3 tn) {
    vec3 dp1 = dFdx(P), dp2 = dFdy(P);
    vec2 duv1 = dFdx(uv), duv2 = dFdy(uv);
    vec3 dp2perp = cross(dp2, N), dp1perp = cross(N, dp1);
    vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
    float invmax = inversesqrt(max(dot(T, T), dot(B, B)) + 1e-20);
    return normalize(T * (tn.x * invmax) + B * (tn.y * invmax) + N * tn.z);
}

float materialTransmission(uint id) { return mats[id].extra.x; }

// Opacity of alpha-masked materials (normal texture blue channel); 1 otherwise.
float materialOpacity(uint id, vec2 uv) {
    Material m = mats[id];
    if (m.emission.w < 0.5 || m.tex.y < 0.0) return 1.0;
    return texture(uNormalTex, vec3(uv * m.tex.zw, m.tex.y)).b;
}

// Fills albedo/roughness/normal perturbation from the material and world position.
void evalMaterialUv(uint id, vec3 P, vec2 uv, inout vec3 N, out vec3 albedo, out float rough, out float metal, out vec3 emission);
void evalMaterial(uint id, vec3 P, inout vec3 N, out vec3 albedo, out float rough, out float metal, out vec3 emission) {
    evalMaterialUv(id, P, vec2(0.0), N, albedo, rough, metal, emission);
}
void evalMaterialUv(uint id, vec3 P, vec2 uvIn, inout vec3 N, out vec3 albedo, out float rough, out float metal, out vec3 emission) {
    Material m = mats[id];
    albedo = m.albedoRough.rgb;
    rough = m.albedoRough.a;
    metal = m.params.x;
    emission = m.emission.rgb;
    uint pat = uint(m.params.y + 0.5);
    float sc = m.params.z;
    vec3 q = P * sc + m.params.w * 13.7;
    float var = m.tint.w;
    float px = pat == PAT_PLAIN ? 0.0 : pixelWidth(P);

    if (pat == PAT_PLANKS) {
        // 1.2 x 0.2 m planks along X, staggered rows, per-plank tone and grain.
        vec2 p = P.xz;
        float row = floor(p.y / 0.2);
        float off = hash12(vec2(row, m.params.w)) * 1.2;
        float col = floor((p.x + off) / 1.2);
        vec2 local = vec2(fract((p.x + off) / 1.2), fract(p.y / 0.2));
        float tone = hash12(vec2(col, row) + m.params.w);
        float grain = fbm(vec3(p.x * 2.0, p.y * 60.0, tone * 10.0), 60.0 * px);
        float rings = sin((p.y * 40.0 + grain * 6.0) * 3.0) * 0.5 + 0.5;
        albedo = mix(m.albedoRough.rgb, m.tint.rgb, clamp(tone * 0.7 + rings * 0.25 + grain * 0.2, 0.0, 1.0));
        float seam = min(min(local.x, 1.0 - local.x) * 1.2, min(local.y, 1.0 - local.y) * 0.2);
        float groove = smoothstep(0.0, 0.0015, seam);
        albedo *= mix(0.45, 1.0, groove);
        rough = mix(0.75, m.albedoRough.a, groove) + (grain - 0.5) * 0.1;
    } else if (pat == PAT_PAINT) {
        // Roller "orange peel": low-amplitude bumps, roughness varies with them.
        float n = fbm(q, sc * px);
        albedo *= 1.0 + (n - 0.5) * var;
        float seen = clamp(1.0 / max(7.0 * sc * px, 1e-6) - 1.0, 0.0, 1.0);
        if (seen > 0.0) {
            vec4 bump = vnoiseSlope(q * 7.0) * seen;
            rough = clamp(rough + (bump.x - 0.5 * seen) * 0.12, 0.05, 1.0);
            vec3 g = bump.yzw * 0.37;
            N = normalize(N - (g - N * dot(g, N)) * 0.35);
        }
    } else if (pat == PAT_FABRIC) {
        vec3 a = abs(N);
        vec2 uv = a.y > 0.5 ? P.xz : (a.x > 0.5 ? P.zy : P.xy);
        uv *= sc;
        float wx = sin(uv.x * 2.0 * PI) * 0.5 + 0.5;
        float wy = sin(uv.y * 2.0 * PI) * 0.5 + 0.5;
        float weave = mix(wx, wy, step(0.5, fract(floor(uv.x) * 0.5 + floor(uv.y) * 0.5)));
        float n = fbm(vec3(uv * 0.05, m.params.w), 0.05 * sc * px);
        albedo = mix(m.albedoRough.rgb, m.tint.rgb, n * var) * (0.8 + 0.2 * weave);
        rough = 0.9;
    } else if (pat == PAT_WOODGRAIN) {
        float g = fbm(vec3(P.x * 1.5, P.y * 20.0, P.z * 1.5) * sc + m.params.w, 20.0 * sc * px);
        float rings = sin(g * 40.0) * 0.5 + 0.5;
        albedo = mix(m.albedoRough.rgb, m.tint.rgb, rings * var);
        rough = clamp(rough + (g - 0.5) * 0.15, 0.05, 1.0);
    } else if (pat == PAT_GROUND) {
        float n = fbm(q * 0.5, 0.5 * sc * px);
        float n2 = fbm(q * 4.0, 4.0 * sc * px);
        albedo = mix(m.albedoRough.rgb, m.tint.rgb, smoothstep(0.35, 0.65, n)) * (0.85 + 0.3 * n2);
    } else if (pat == PAT_FACADE) {
        // Window grid: 3 m floors, 2.5 m bays; dark glazing that reflects.
        vec3 a = abs(N);
        vec2 f = a.x > 0.5 ? P.zy : P.xy;
        vec2 cell = fract(f / vec2(2.5, 3.0));
        bool win = cell.x > 0.25 && cell.x < 0.75 && cell.y > 0.3 && cell.y < 0.8 && P.y > 0.5;
        float n = vnoise(vec3(floor(f / vec2(2.5, 3.0)), m.params.w));
        albedo = win ? vec3(0.02, 0.025, 0.03) : m.albedoRough.rgb * (0.9 + 0.2 * n);
        rough = win ? 0.05 : m.albedoRough.a;
        if (win && n > 0.7) emission = vec3(30.0, 24.0, 16.0) * (n - 0.6);  // some lit rooms
    }
    // Procedural textures (generated on the CPU from code): albedo multiplies the
    // material colour, alpha is the roughness.
    vec2 tuv = uvIn * m.tex.zw;
    if (m.tex.x >= 0.0) {
        vec4 t = texture(uAlbedoTex, vec3(tuv, m.tex.x));
        albedo *= t.rgb;
        rough = t.a;
    }
#ifdef D3_FRAGMENT_DERIVATIVES
    if (m.tex.y >= 0.0) {
        vec2 nxy = texture(uNormalTex, vec3(tuv, m.tex.y)).rg * 2.0 - 1.0;
        vec3 tn = vec3(nxy, sqrt(max(0.0, 1.0 - dot(nxy, nxy))));
        N = perturbNormal(N, P, tuv, tn);
    }
#endif
}

#endif
