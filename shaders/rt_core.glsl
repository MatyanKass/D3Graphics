// Ray tracing shading core, shared by both backends (docs/specs/2026-12-02-raytracing-design.md).
// Everything here works on a plain Hit record; only rtTraceClosest / rtOccluded differ:
//   rt_backend_query.glsl     compute shaders, rayQueryEXT
//   rt_backend_pipeline.glsl  raygen shaders, traceRayEXT (+ rt.rchit / rt.rmiss / rt_shadow.rmiss)
// The backend enables GL_EXT_ray_query or GL_EXT_ray_tracing before including this file.
//
// Units: everything inside is absolute radiance (cd/m2); the result is pre-exposed
// (multiplied by E.exposure) only when written to the HDR target, like the raster shaders.
#ifndef D3_RT_CORE_GLSL
#define D3_RT_CORE_GLSL

// The shared material/lighting code is written for fragment shaders: implicit-LOD texture
// lookups and derivatives do not exist here. Fixed LOD 2 (1024 -> 256 texels) keeps
// textures seen through glass from aliasing; normal maps are not applied in RT shading.
#define texture(s, c) textureLod(s, c, 2.0)
#define dFdx(x) ((x) * 0.0)
#define dFdy(x) ((x) * 0.0)
#include "lighting.glsl"
#include "materials.glsl"
#include "water.glsl"
#undef texture
#undef dFdx
#undef dFdy

// ---- Resources (set 1) ------------------------------------------------------
layout(set = 1, binding = 0) uniform accelerationStructureEXT uTlas;
layout(std430, set = 1, binding = 1) readonly buffer RtVerts { float rtV[]; };     // scene vertices, 8 floats each
layout(std430, set = 1, binding = 2) readonly buffer RtIdx { uint rtI[]; };        // scene indices
// Matches RtDrawInfo in renderer.cpp. info: x firstIndex, y vertexOffset (int bits),
// z material, w kind (0 opaque, 1 glass, 2 glass outer, 3 water) | flags << 8 (bit 0 thin, bit 1 two-sided).
struct DrawInfo {
    mat4 model;
    mat4 normalMat;
    uvec4 info;
};
layout(std430, set = 1, binding = 3) readonly buffer RtDraws { DrawInfo rtDraws[]; };
layout(set = 1, binding = 4) uniform sampler2D uRtDepth;                          // prepass depth (reverse-Z)
layout(set = 1, binding = 5) uniform sampler2D uRtScene;                          // lit opaque frame, pre-exposed
layout(set = 1, binding = 6, rgba16f) uniform writeonly image2D uRtOut;           // HDR target
layout(set = 1, binding = 7, r8) uniform writeonly image2D uRtShadowOut;          // sun visibility mask
layout(std430, set = 1, binding = 8) readonly buffer RtWaterVerts { float rtWV[]; };  // water mesh, local space
layout(std430, set = 1, binding = 9) readonly buffer RtWaterIdx { uint rtWI[]; };

// Instance masks (TLAS)
const uint RT_MASK_OPAQUE_SHADOW = 0x01u;    // opaque, casts shadows
const uint RT_MASK_TRANSMISSIVE = 0x02u;     // glass, water
const uint RT_MASK_OPAQUE_NOSHADOW = 0x04u;  // opaque, castsShadow = false
const uint RT_MASK_OPAQUE = 0x05u;
const uint RT_MASK_ALL = 0xFFu;

const uint RT_KIND_OPAQUE = 0u;
const uint RT_KIND_WATER = 3u;

struct Hit {
    float t;
    uint inst;   // instance custom index = draw index (water: its own DrawInfo entry)
    uint prim;
    vec2 bary;
};

// Implemented by the backend.
bool rtTraceClosest(vec3 o, vec3 d, float tMin, float tMax, uint mask, out Hit h);
bool rtOccluded(vec3 o, vec3 d, float tMin, float tMax, uint mask);

// ---- Small helpers ------------------------------------------------------------
uint rtHash(uint x) {
    x ^= x >> 16; x *= 0x7feb352du;
    x ^= x >> 15; x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}
// Per pixel, per frame random number in [0, 1).
float rtRand(ivec2 px, uint salt) {
    uint h = rtHash(uint(px.x) * 1973u + uint(px.y) * 9277u + uint(F.taa.z) * 26699u + salt * 104729u);
    return float(h >> 8) * (1.0 / 16777216.0);
}

vec3 rtWorldFromDepth(ivec2 q, float dz) {
    vec2 uv = (vec2(q) + 0.5) * F.screen.zw;
    vec4 w = F.invViewProj * vec4(uv * 2.0 - 1.0, dz, 1.0);
    return w.xyz / w.w;
}

// A direction towards a uniformly sampled point of the sun disk (physical penumbra).
vec3 rtSunDir(ivec2 px, uint salt) {
    vec3 L = F.sunDir.xyz;
    vec3 t = normalize(abs(L.y) < 0.9 ? cross(L, vec3(0, 1, 0)) : cross(L, vec3(1, 0, 0)));
    vec3 b = cross(L, t);
    float r = tan(F.sunDir.w) * sqrt(rtRand(px, salt));
    float ph = 6.2831853 * rtRand(px, salt + 1u);
    return normalize(L + (t * cos(ph) + b * sin(ph)) * r);
}

// Sky (and the sun disk) in direction d, absolute units.
vec3 rtSky(vec3 d) {
    vec3 L = skyLut(d);
    float cosA = dot(d, F.sunDir.xyz);
    float r = F.sunDir.w;
    if (cosA > cos(r) && F.sunDir.y > -r) {
        float x = acos(clamp(cosA, -1.0, 1.0)) / r;
        float mu = sqrt(max(0.0, 1.0 - x * x));
        float limb = (1.0 - 0.6 * (1.0 - mu)) / (1.0 - 0.6 / 3.0);
        L += F.sunIlluminance.rgb / (PI * r * r) * limb;
    }
    return L;
}

// Where a path runs out of interfaces: what the surroundings send on average.
vec3 rtEnv(vec3 P, vec3 d) { return insideRoom(P) ? F.indirect.rgb / PI : rtSky(d); }

// ---- Dielectrics -------------------------------------------------------------------
// Exact unpolarised Fresnel reflectance; eta = n1 / n2. Returns 1 on total internal reflection.
float rtFresnel(float cosI, float eta, out float cosT) {
    float sinT2 = eta * eta * (1.0 - cosI * cosI);
    if (sinT2 >= 1.0) { cosT = 0.0; return 1.0; }
    cosT = sqrt(1.0 - sinT2);
    float rs = (eta * cosI - cosT) / (eta * cosI + cosT);
    float rp = (cosI - eta * cosT) / (cosI + eta * cosT);
    return 0.5 * (rs * rs + rp * rp);
}

// (n_d, Abbe V_d). MaterialGPU::extra: y = IOR (0 -> 1.52), z = Abbe (0 = no dispersion),
// w = flags (bit 0 thin sheet).
vec2 materialIor(uint id) {
    vec4 e = mats[id].extra;
    return vec2(e.y > 0.0 ? e.y : 1.52, max(e.z, 0.0));
}
bool materialThin(uint id) { return (uint(mats[id].extra.w + 0.5) & 1u) != 0u; }
const vec2 kWaterIor = vec2(1.333, 55.7);
const vec2 kAirIor = vec2(1.0, 0.0);
const vec3 kGlassAbsorb = vec3(9.0, 4.0, 7.0);  // 1/m: soda-lime, slightly green
const float kThinGlassThickness = 0.004;         // m

// Refractive index for colour channel ch (0 R 650 nm, 1 G 550 nm, 2 B 450 nm) from a
// Cauchy fit n = A + B / lambda^2 through n_d (587.6 nm) and V_d = (n_d - 1) / (n_F - n_C).
// ch < 0 or V = 0: n_d.
float iorAt(vec2 ndV, int ch) {
    if (ch < 0 || ndV.y <= 0.0) return ndV.x;
    const float lF = 0.4861, lC = 0.6563, ld = 0.5876;
    float B = (ndV.x - 1.0) / ndV.y / (1.0 / (lF * lF) - 1.0 / (lC * lC));
    float A = ndV.x - B / (ld * ld);
    float l = ch == 0 ? 0.65 : (ch == 1 ? 0.55 : 0.45);
    return A + B / (l * l);
}

// Is P inside the water body (local box under the height field)?
bool rtInsideWater(vec3 P) {
    if (F.rt.w < 0.0) return false;
    mat4 M = Wt.toWorld;
    vec3 l = transpose(mat3(M)) * (P - M[3].xyz);  // placement is rigid
    vec2 hs = Wt.size.xy * 0.5;
    if (abs(l.x) > hs.x + 1e-4 || abs(l.z) > hs.y + 1e-4 || l.y < -1e-4) return false;
    vec2 n = Wt.size.zw;
    vec2 g = clamp((l.xz / Wt.size.xy + 0.5) * (n - 1.0), vec2(0.0), n - 1.0);
    ivec2 c = ivec2(floor(g));
    vec2 f = g - vec2(c);
    float h = mix(mix(waterH(c), waterH(c + ivec2(1, 0)), f.x), mix(waterH(c + ivec2(0, 1)), waterH(c + ivec2(1, 1)), f.x), f.y);
    return l.y < h;
}

// ---- Hit decoding -------------------------------------------------------------------------
struct HitInfo {
    vec3 P;       // world
    vec3 Ng;      // geometric normal, oriented like the authored vertex normals (outward)
    vec3 Ns;      // interpolated shading normal
    vec2 uv;
    uint material;
    uint kind;
    uint flags;
};

void rtVertex(bool water, uint i, out vec3 p, out vec3 n, out vec2 uv) {
    uint b = i * 8u;
    if (water) {
        p = vec3(rtWV[b], rtWV[b + 1u], rtWV[b + 2u]);
        n = vec3(rtWV[b + 3u], rtWV[b + 4u], rtWV[b + 5u]);
        uv = vec2(rtWV[b + 6u], rtWV[b + 7u]);
    } else {
        p = vec3(rtV[b], rtV[b + 1u], rtV[b + 2u]);
        n = vec3(rtV[b + 3u], rtV[b + 4u], rtV[b + 5u]);
        uv = vec2(rtV[b + 6u], rtV[b + 7u]);
    }
}

HitInfo rtDecode(Hit h) {
    DrawInfo di = rtDraws[h.inst];
    HitInfo hi;
    hi.kind = di.info.w & 0xFFu;
    hi.flags = di.info.w >> 8;
    hi.material = di.info.z;
    bool water = hi.kind == RT_KIND_WATER;
    uint base = di.info.x + h.prim * 3u;
    int vo = int(di.info.y);
    uint i0 = uint(int(water ? rtWI[base] : rtI[base]) + vo);
    uint i1 = uint(int(water ? rtWI[base + 1u] : rtI[base + 1u]) + vo);
    uint i2 = uint(int(water ? rtWI[base + 2u] : rtI[base + 2u]) + vo);
    vec3 p0, p1, p2, n0, n1, n2;
    vec2 t0, t1, t2;
    rtVertex(water, i0, p0, n0, t0);
    rtVertex(water, i1, p1, n1, t1);
    rtVertex(water, i2, p2, n2, t2);
    vec3 b = vec3(1.0 - h.bary.x - h.bary.y, h.bary.x, h.bary.y);
    vec3 pl = p0 * b.x + p1 * b.y + p2 * b.z;
    vec3 nl = n0 * b.x + n1 * b.y + n2 * b.z;
    hi.uv = t0 * b.x + t1 * b.y + t2 * b.z;
    hi.P = (di.model * vec4(pl, 1.0)).xyz;
    mat3 nm = mat3(di.normalMat);
    vec3 ng = nm * cross(p1 - p0, p2 - p0);
    hi.Ng = length(ng) > 1e-20 ? normalize(ng) : vec3(0, 1, 0);
    hi.Ns = dot(nl, nl) > 1e-12 ? normalize(nm * nl) : hi.Ng;
    // Front/back comes from the geometric normal against the ray, not from the winding:
    // orient the geometric normal like the authored (outward) vertex normals.
    if (dot(hi.Ng, hi.Ns) < 0.0) hi.Ng = -hi.Ng;
    return hi;
}

// ---- Shading of opaque end points ---------------------------------------------------------------
// Surface shading in RT where the raster frame cannot be reused: sun with a shadow ray,
// window light, interreflection estimate / ambient cube, ceiling lamp. Absolute units.
vec3 rtShade(HitInfo hi, vec3 d, ivec2 px) {
    bool back = dot(hi.Ng, d) > 0.0;
    vec3 Ng = back ? -hi.Ng : hi.Ng;
    Surface s;
    s.P = hi.P;
    s.N = back ? -hi.Ns : hi.Ns;
    if (dot(s.N, -d) <= 0.0) s.N = Ng;
    s.V = -d;
    evalMaterialUv(hi.material, s.P, hi.uv, s.N, s.albedo, s.rough, s.metal, s.emission);
    s.rough = clamp(s.rough, 0.02, 1.0);
    s.transmission = materialTransmission(hi.material);
    vec3 col = s.emission;
    bool inside = insideRoom(s.P);
    float NoV = max(dot(s.N, s.V), 1e-4);
    vec3 f0 = mix(vec3(0.04), s.albedo, s.metal);
    vec2 ab = envBRDFApprox(NoV, s.rough);
    vec3 specAmb = f0 * ab.x + ab.y;
    vec3 diffAlb = (1.0 - s.metal) * s.albedo;

    // Sun, one shadow ray to a point on the disk (opaque occluders only)
    vec3 Ls = rtSunDir(px, 31u);
    if (F.sunDir.y > -0.02 && dot(s.N, F.sunDir.xyz) > 0.0 && dot(Ng, Ls) > 0.0) {
        float eps = 1e-3 + 1e-4 * distance(s.P, F.camPos.xyz);
        if (!rtOccluded(s.P + Ng * eps, Ls, 0.0, 1e4, RT_MASK_OPAQUE_SHADOW)) {
            vec3 E = F.sunIlluminance.rgb * (inside ? F.windowMin.w : 1.0);
            col += brdfDirect(s, F.sunDir.xyz, F.sunDir.w) * E;
        }
    }
    if (inside) {
        if (F.windowRadiance.w > 0.5) {
            vec3 a = F.windowMin.xyz, b = F.windowMax.xyz;
            float ff = polygonIrradianceFactor(s.P, s.N, vec3(a.x, a.y, a.z), vec3(b.x, a.y, a.z), vec3(b.x, b.y, a.z),
                                               vec3(a.x, b.y, a.z));
            col += diffAlb / PI * F.windowRadiance.rgb * F.windowMax.w * ff;
        }
        col += diffAlb / PI * F.indirect.rgb * (1.0 + s.transmission) + specAmb * F.indirect.rgb / PI;
    } else {
        col += diffAlb / PI * ambientCube(s.N);
        vec3 R = reflect(-s.V, s.N);
        R.y = max(R.y, 0.01);
        col += specAmb * skyLut(normalize(R));
    }
    if (F.lampIntensity.w > 0.5) {
        vec3 dl = F.lampPos.xyz - s.P;
        float dist2 = max(dot(dl, dl), 1e-4);
        vec3 Ld = dl * inversesqrt(dist2);
        float aMin = clamp(F.lampPos.w / sqrt(dist2), 0.0, 1.0);
        float emitCos = F.lampDir.w > 0.5 ? max(0.0, dot(-Ld, F.lampDir.xyz)) : 1.0;
        vec3 E = F.lampIntensity.rgb * emitCos / dist2;
        if (emitCos > 0.0 && dot(s.N, Ld) > 0.0) col += brdfDirect(s, Ld, aMin) * E * lampShadow(s.P, s.N, vec2(px));
    }
    return col;
}

// Lit radiance of an opaque point: the raster frame where the point is what the camera
// sees there (keeps GI, SSAO, PCSS, lamp...), RT shading elsewhere.
vec3 rtEndpoint(HitInfo hi, vec3 d, ivec2 px) {
    vec4 c = F.viewProj * vec4(hi.P, 1.0);
    if (c.w > 1e-4) {
        vec2 uv = c.xy / c.w * 0.5 + 0.5;
        if (all(greaterThanEqual(uv, vec2(0.0))) && all(lessThan(uv, vec2(1.0)))) {
            ivec2 sz = textureSize(uRtDepth, 0);
            ivec2 q = clamp(ivec2(uv * vec2(sz)), ivec2(0), sz - 1);
            float dz = texelFetch(uRtDepth, q, 0).r;
            if (dz > 0.0) {
                float a = distance(hi.P, F.camPos.xyz);
                float b = distance(rtWorldFromDepth(q, dz), F.camPos.xyz);
                if (abs(a - b) <= 0.01 * a) return texelFetch(uRtScene, q, 0).rgb / max(E.exposure, 1e-12);
            }
        }
    }
    return rtShade(hi, d, px);
}

// The reflected branch: what a mirror direction sees (opaque scene or sky).
vec3 rtTraceOpaque(vec3 o, vec3 d, ivec2 px) {
    Hit h;
    if (!rtTraceClosest(o, d, 0.0, 1e4, RT_MASK_OPAQUE, h)) return rtSky(d);
    return rtEndpoint(rtDecode(h), d, px);
}

// ---- Dielectric path -------------------------------------------------------------------------
struct PathOut {
    vec3 refl;       // reflected branch at the first interface (all wavelengths)
    vec3 trans;      // transmitted branch
    bool dispersed;  // a dispersive interface changed the path for channel ch
};

const int RT_STACK = 4;

// Follows the transmitted branch from the first transmissive hit `first` of the ray (o, d)
// through up to F.rt.z interfaces. ch = colour channel for dispersion (-1: n_d everywhere).
void rtPath(vec3 o, vec3 d, Hit first, int ch, bool wantRefl, ivec2 px, inout PathOut po) {
    vec3 T = vec3(1.0);
    bool inWater = rtInsideWater(o);
    uint stack[RT_STACK];  // glass materials we are inside (innermost last)
    int sp = 0;
    Hit h = first;
    int maxB = int(F.rt.z + 0.5);
    for (int b = 0; b < 32; ++b) {
        if (b >= maxB) { po.trans += T * rtEnv(o, d); return; }
        if (b > 0 && !rtTraceClosest(o, d, 0.0, 1e4, RT_MASK_ALL, h)) { po.trans += T * rtSky(d); return; }
        // Beer-Lambert in the medium the segment ran through
        vec3 absorb = inWater ? Wt.absorb.rgb : (sp > 0 ? kGlassAbsorb : vec3(0.0));
        T *= exp(-absorb * h.t);
        HitInfo hi = rtDecode(h);
        if (hi.kind == RT_KIND_OPAQUE) { po.trans += T * rtEndpoint(hi, d, px); return; }
        bool front = dot(hi.Ng, d) < 0.0;
        vec3 Ngf = front ? hi.Ng : -hi.Ng;  // faces the incoming ray
        vec3 Nf = front ? hi.Ns : -hi.Ns;
        if (dot(Nf, d) >= -1e-4) Nf = Ngf;
        float cosI = clamp(-dot(Nf, d), 0.0, 1.0);
        float eps = 3e-5 + 1e-6 * length(hi.P);
        bool water = hi.kind == RT_KIND_WATER;
        if (!water && (hi.flags & 1u) != 0u) {  // Material::thinGlass, mirrored into the draw flags
            // Thin sheet (window pane): a slab, both faces, no bending, no dispersion.
            float n = materialIor(hi.material).x;
            float cosT;
            float R1 = rtFresnel(cosI, 1.0 / n, cosT);
            vec3 A = exp(-kGlassAbsorb * kThinGlassThickness / max(cosT, 0.2));
            vec3 den = vec3(1.0) - R1 * R1 * A * A;
            vec3 Rs = R1 + (1.0 - R1) * (1.0 - R1) * R1 * A * A / den;
            vec3 Ts = (1.0 - R1) * (1.0 - R1) * A / den;
            if (b == 0 && wantRefl) po.refl += T * Rs * rtTraceOpaque(hi.P + Ngf * eps, reflect(d, Nf), px);
            T *= Ts;
            o = hi.P - Ngf * eps;
            continue;
        }
        // Media on both sides: glass from the stack, water from the geometry (so a water
        // face coinciding with a glass face gives one glass <-> water interface).
        vec2 iorHere = inWater ? kWaterIor : (sp > 0 ? materialIor(stack[sp - 1]) : kAirIor);
        bool nextInWater;
        vec2 iorNext;
        if (water) {
            nextInWater = front;
            iorNext = front ? kWaterIor : (sp > 0 ? materialIor(stack[sp - 1]) : kAirIor);
        } else {
            nextInWater = rtInsideWater(hi.P - Ngf * 5e-4);
            vec2 glassNext = front ? materialIor(hi.material) : (sp > 1 ? materialIor(stack[sp - 2]) : kAirIor);
            iorNext = nextInWater ? kWaterIor : glassNext;
        }
        if (ch >= 0 && (iorHere.y > 0.0 || iorNext.y > 0.0) && abs(iorHere.x - iorNext.x) > 1e-4) po.dispersed = true;
        float n1 = iorAt(iorHere, ch), n2 = iorAt(iorNext, ch);
        float cosT;
        float R = rtFresnel(cosI, n1 / n2, cosT);
        if (b == 0 && wantRefl && R < 1.0) po.refl += T * R * rtTraceOpaque(hi.P + Ngf * eps, reflect(d, Nf), px);
        if (R >= 1.0) {  // total internal reflection: stay in this medium
            d = reflect(d, Nf);
            o = hi.P + Ngf * eps;
            continue;
        }
        T *= 1.0 - R;
        vec3 nd = refract(d, Nf, n1 / n2);
        if (dot(nd, Ngf) >= 0.0 || dot(nd, nd) < 0.5) nd = d;  // shading normal far from geometry
        d = normalize(nd);
        o = hi.P - Ngf * eps;
        if (!water) {
            if (front) {
                if (sp == RT_STACK) sp = RT_STACK - 1;
                stack[sp] = hi.material;
                ++sp;
            } else if (sp > 0) {
                --sp;
            }
        }
        inWater = nextInWater;
    }
    po.trans += T * rtEnv(o, d);
}

// ---- Pass entry points ----------------------------------------------------------------------------
// Sun visibility of the surface the camera sees at px (opaque.frag reads it instead of PCSS).
void rtShadowMain(ivec2 px) {
    ivec2 sz = imageSize(uRtShadowOut);
    if (any(greaterThanEqual(px, sz))) return;
    float dz = texelFetch(uRtDepth, px, 0).r;
    if (dz <= 0.0 || F.sunDir.y < -0.02) { imageStore(uRtShadowOut, px, vec4(1.0)); return; }
    vec3 P = rtWorldFromDepth(px, dz);
    // Geometric normal from the depth buffer (the neighbour on the nearer side per axis).
    ivec2 xl = max(px - ivec2(1, 0), ivec2(0)), xr = min(px + ivec2(1, 0), sz - 1);
    ivec2 yd = max(px - ivec2(0, 1), ivec2(0)), yu = min(px + ivec2(0, 1), sz - 1);
    float dl = texelFetch(uRtDepth, xl, 0).r, dr = texelFetch(uRtDepth, xr, 0).r;
    float dd = texelFetch(uRtDepth, yd, 0).r, du = texelFetch(uRtDepth, yu, 0).r;
    vec3 dx = abs(dl - dz) < abs(dr - dz) ? P - rtWorldFromDepth(xl, dl) : rtWorldFromDepth(xr, dr) - P;
    vec3 dy = abs(dd - dz) < abs(du - dz) ? P - rtWorldFromDepth(yd, dd) : rtWorldFromDepth(yu, du) - P;
    vec3 N = cross(dx, dy);
    N = dot(N, N) > 1e-20 ? normalize(N) : normalize(F.camPos.xyz - P);
    if (dot(N, F.camPos.xyz - P) < 0.0) N = -N;
    vec3 L = rtSunDir(px, 3u);
    float vis = 0.0;
    if (dot(N, L) > 0.0) {
        float dist = distance(P, F.camPos.xyz);
        vec3 o = P + N * (5e-4 + 1e-3 * dist);
        vis = rtOccluded(o, L, 0.0, 1e4, RT_MASK_OPAQUE_SHADOW) ? 0.0 : 1.0;
    }
    imageStore(uRtShadowOut, px, vec4(vis));
}

// Glass and water: replaces the pixel where a transmissive surface is in front of the
// opaque scene; untouched elsewhere.
void rtTransMain(ivec2 px) {
    ivec2 sz = imageSize(uRtOut);
    if (any(greaterThanEqual(px, sz))) return;
    float dz = texelFetch(uRtDepth, px, 0).r;
    vec3 o = F.camPos.xyz;
    vec3 P = rtWorldFromDepth(px, dz > 0.0 ? dz : 0.5);
    vec3 d = normalize(P - o);
    float tMax = dz > 0.0 ? length(P - o) * 1.001 : 1e4;
    Hit h;
    if (!rtTraceClosest(o, d, 0.0, tMax, RT_MASK_TRANSMISSIVE, h)) return;
    int mode = int(F.rt.y + 0.5);
    vec3 L;
    if (mode == 1) {
        // Hero wavelength: one colour channel per pixel per frame, weight 3; TAA integrates.
        // The green path is the control variate: out = L_G + 3 e_c (L_c[c] - L_G[c]), whose
        // mean over c is exactly (L_R[r], L_G[g], L_B[b]); noise only where dispersion
        // really separates the colours (the fringes), none elsewhere.
        PathOut g = PathOut(vec3(0.0), vec3(0.0), false);
        rtPath(o, d, h, 1, true, px, g);
        L = g.refl + g.trans;
        int ch = min(int(rtRand(px, 7u) * 3.0), 2);
        if (g.dispersed && ch != 1) {
            PathOut c = PathOut(vec3(0.0), vec3(0.0), false);
            rtPath(o, d, h, ch, false, px, c);
            float diff = 3.0 * (c.trans[ch] - g.trans[ch]);
            L[ch] = max(L[ch] + diff, 0.0);
        }
    } else if (mode >= 2) {
        // Three paths (R, G, B); the extra two only where dispersion bent the path.
        PathOut g = PathOut(vec3(0.0), vec3(0.0), false);
        rtPath(o, d, h, 1, true, px, g);
        L = g.refl + g.trans;
        if (g.dispersed) {
            PathOut r = PathOut(vec3(0.0), vec3(0.0), false), bl = PathOut(vec3(0.0), vec3(0.0), false);
            rtPath(o, d, h, 0, false, px, r);
            rtPath(o, d, h, 2, false, px, bl);
            L = g.refl + vec3(r.trans.r, g.trans.g, bl.trans.b);
        }
    } else {
        PathOut po = PathOut(vec3(0.0), vec3(0.0), false);
        rtPath(o, d, h, -1, true, px, po);
        L = po.refl + po.trans;
    }
    imageStore(uRtOut, px, vec4(min(L * E.exposure, vec3(60000.0)), 1.0));
}

#endif
