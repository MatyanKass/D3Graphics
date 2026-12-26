// Surface lighting: GGX specular, Lambert diffuse, sun with physical penumbra (PCSS),
// window as an area light (polygon form factor), interreflection estimate, lamp.
#ifndef D3_LIGHTING_GLSL
#define D3_LIGHTING_GLSL
#include "atmosphere.glsl"

layout(set = 0, binding = 1) uniform sampler2D uShadow;   // raw depth, nearest
layout(set = 0, binding = 2) uniform sampler2D uSkyLut;   // sky-view LUT (cd/m2, not exposed)
layout(set = 0, binding = 10) uniform sampler2D uLampShadow;  // ceiling lamp, raw depth
#ifdef D3_RT_SHADOW_MASK
layout(set = 1, binding = 8) uniform sampler2D uRtShadow;     // RT sun visibility per pixel (opaque pass only)
#endif

// What a frame has at all. The opaque shader is also compiled for one set of answers each, so that code which cannot run
// takes no registers; -1 asks the frame. Order as in Renderer::opaqueFor().
#ifdef D3_SWITCHES
layout(constant_id = 1) const int kHasSunShadow = -1;
layout(constant_id = 2) const int kHasRtShadow = -1;
layout(constant_id = 3) const int kHasSsr = -1;
layout(constant_id = 4) const int kHasWindow = -1;
layout(constant_id = 5) const int kHasLamp = -1;
layout(constant_id = 6) const int kHasLampShadow = -1;
layout(constant_id = 7) const int kHasAo = -1;
layout(constant_id = 8) const int kHasGi = -1;
#define HAS(k, frame) (k < 0 ? (frame) > 0.5 : k > 0)
#else
#define HAS(k, frame) ((frame) > 0.5)
#endif

// ---- BRDF -----------------------------------------------------------------
float D_GGX(float NoH, float a) {
    float a2 = a * a;
    float d = (NoH * a2 - NoH) * NoH + 1.0;
    return a2 / (PI * d * d + 1e-7);
}
float V_SmithGGXCorrelated(float NoV, float NoL, float a) {
    float a2 = a * a;
    float gv = NoL * sqrt(NoV * NoV * (1.0 - a2) + a2);
    float gl = NoV * sqrt(NoL * NoL * (1.0 - a2) + a2);
    return 0.5 / (gv + gl + 1e-7);
}
vec3 F_Schlick(vec3 f0, float VoH) {
    float f = pow(1.0 - VoH, 5.0);
    return f0 + (vec3(1.0) - f0) * f;
}
// Split-sum environment BRDF, analytic fit (Karis, mobile).
vec2 envBRDFApprox(float NoV, float rough) {
    const hvec4 c0 = hvec4(-1.0, -0.0275, -0.572, 0.022);
    const hvec4 c1 = hvec4(1.0, 0.0425, 1.04, -0.04);
    hvec4 r = hfloat(rough) * c0 + c1;
    hfloat a004 = min(r.x * r.x, exp2(hfloat(-9.28) * hfloat(NoV))) * r.x + r.y;
    return vec2(hvec2(-1.04, 1.04) * a004 + r.zw);
}

struct Surface {
    vec3 P, N, V;
    vec3 albedo;
    float rough;   // perceptual
    float metal;
    vec3 emission;
    float transmission;  // thin sheets: diffuse light through from the back side
};

// Multi-bounce ambient occlusion (Jimenez et al. 2016, GTAO): light bounces inside the
// occluded region, so bright surfaces lose much less than the raw visibility says.
float aoMultiBounce(float ao, vec3 albedo) {
    hfloat a = hfloat(luma(albedo)), v = hfloat(ao);
    hfloat A = hfloat(2.0404) * a - hfloat(0.3324), B = hfloat(-4.7951) * a + hfloat(0.6417), C = hfloat(2.7552) * a + hfloat(0.6903);
    return float(max(v, ((v * A + B) * v + C) * v));
}

vec3 brdfDirect(Surface s, vec3 L, float aMin) {
    vec3 H = normalize(L + s.V);
    float NoL = max(dot(s.N, L), 0.0);
    float NoV = max(dot(s.N, s.V), 1e-4);
    float NoH = max(dot(s.N, H), 0.0);
    float VoH = max(dot(s.V, H), 0.0);
    float a = max(s.rough * s.rough, aMin);
    vec3 f0 = mix(vec3(0.04), s.albedo, s.metal);
    vec3 Fr = F_Schlick(f0, VoH);
    vec3 spec = D_GGX(NoH, a) * V_SmithGGXCorrelated(NoV, NoL, a) * Fr;
    vec3 diff = (1.0 - s.metal) * s.albedo / PI * (vec3(1.0) - Fr);
    return (diff + spec) * NoL;
}

// ---- Sun shadow: PCSS with the physical penumbra ----------------------------
const vec2 kPoisson[16] = vec2[](
    vec2(-0.94201624, -0.39906216), vec2(0.94558609, -0.76890725), vec2(-0.09418410, -0.92938870),
    vec2(0.34495938, 0.29387760), vec2(-0.91588581, 0.45771432), vec2(-0.81544232, -0.87912464),
    vec2(-0.38277543, 0.27676845), vec2(0.97484398, 0.75648379), vec2(0.44323325, -0.97511554),
    vec2(0.53742981, -0.47373420), vec2(-0.26496911, -0.41893023), vec2(0.79197514, 0.19090188),
    vec2(-0.24188840, 0.99706507), vec2(-0.81409955, 0.91437590), vec2(0.19984126, 0.78641367),
    vec2(0.14383161, -0.14100790));

// One point in each quarter of the disk, at different distances from the middle.
const vec2 kQuad[4] = vec2[](vec2(0.27, 0.22), vec2(-0.42, 0.45), vec2(-0.55, -0.53), vec2(0.68, -0.62));

float sunShadow(vec3 P, vec3 N, vec2 pixel) {
    if (!HAS(kHasSunShadow, F.shadowExtra.z)) return 1.0;
    float texel = F.shadowParams.x;
    vec3 Pb = P + N * (texel * F.shadowExtra.x);
    vec4 sc = F.shadowViewProj * vec4(Pb, 1.0);
    vec3 s = sc.xyz / sc.w;
    vec2 uv = s.xy * 0.5 + 0.5;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0))) || s.z > 1.0) return 1.0;
    float zr = s.z - F.shadowExtra.y;
    float invRes = 1.0 / float(textureSize(uShadow, 0).x);
    float ang = ignT(pixel) * 2.0 * PI;
    mat2 rot = mat2(cos(ang), sin(ang), -sin(ang), cos(ang));

    // Phones: four texels a read (textureGather), 4 reads for the search and half as many as samples asked for the filter.
    if (F.shadowParams.w < 11.0) {
        float searchR = F.shadowParams.z * invRes, sum = 0.0, cnt = 0.0;
        for (int i = 0; i < 4; ++i) {
            vec4 d = textureGather(uShadow, uv + rot * kQuad[i] * searchR);
            vec4 b = vec4(lessThan(d, vec4(zr)));
            sum += dot(d, b);
            cnt += dot(b, vec4(1.0));
        }
        if (cnt < 0.5) return 1.0;
        float distM = (zr - sum / cnt) * F.shadowParams.y;
        // The 2 x 2 texels of a read are half a texel of the width themselves.
        float r = max(distM * tan(F.sunDir.w) / texel - 0.5, 0.5) * invRes;
        int n = clamp(int(F.shadowParams.w) / 2, 3, 5);
        hfloat lit = hfloat(0.0);
        for (int i = 0; i < 5; ++i) {
            if (i >= n) break;
            // The golden angle again: every number of reads fills the disk.
            float a = 2.3999632 * float(i);
            vec2 o = vec2(cos(a), sin(a)) * sqrt((float(i) + 0.5) / float(n));
            lit += dot(hvec4(greaterThanEqual(textureGather(uShadow, uv + rot * o * r), vec4(zr))), hvec4(0.25));
            if (i == 1 && lit == hfloat(0.0) && cnt > 15.5) return 0.0;
        }
        return float(lit) / float(n);
    }

    // Blocker search: no more reads than the filter makes, or 8.
    int nSearch = clamp(int(F.shadowParams.w), 8, 12);
    float searchR = F.shadowParams.z * invRes;
    float blockSum = 0.0, nBlock = 0.0;
    for (int i = 0; i < 12 && i < nSearch; ++i) {
        float d = textureLod(uShadow, uv + rot * kPoisson[i] * searchR, 0.0).r;
        if (d < zr) { blockSum += d; nBlock += 1.0; }
    }
    if (nBlock < 0.5) return 1.0;
    float zb = blockSum / nBlock;
    // Penumbra width (m) = blocker->receiver distance * 2 tan(sun angular radius)
    float distM = (zr - zb) * F.shadowParams.y;
    float penM = distM * 2.0 * tan(F.sunDir.w);
    float radiusTex = max(penM / texel * 0.5, 1.0);
    float r = radiusTex * invRes;
    int n = int(F.shadowParams.w);
    float lit = 0.0;
    for (int i = 0; i < 16; ++i) {
        if (i >= n) break;
        // In full shadow by the search and by four reads of the filter, which see a slit of light too narrow for the search.
        if (i == 4 && lit == 0.0 && nBlock > float(nSearch) - 0.5) return 0.0;
        float d = textureLod(uShadow, uv + rot * kPoisson[i] * r, 0.0).r;
        lit += d >= zr ? 1.0 : 0.0;
    }
    return lit / float(n);
}

// ---- Ceiling lamp shadow: PCSS in a perspective map -------------------------
// Penumbra (diameter) at the receiver for a disk light of radius r_L:
// w = 2 r_L (z_r - z_b) / z_b, with z the distances from the lamp along its axis.
float lampLinearDepth(float d) {
    float n = F.lampShadowParams.x, f = F.lampShadowParams.y;
    return n * f / (f - d * (f - n));
}
float lampShadow(vec3 P, vec3 N, vec2 pixel) {
    if (!HAS(kHasLampShadow, F.lampShadowParams.w)) return 1.0;
    float res = float(textureSize(uLampShadow, 0).x);
    vec4 c0 = F.lampViewProj * vec4(P, 1.0);
    if (c0.w <= 0.01) return 1.0;
    float zr = c0.w;                                       // distance along the axis
    float tanH = F.lampShadowParams.z;
    float uvPerM = 1.0 / (2.0 * zr * tanH);                // at the receiver depth
    float texelM = 1.0 / (uvPerM * res);
    vec4 c = F.lampViewProj * vec4(P + N * (2.0 * texelM), 1.0);
    vec2 uv = c.xy / c.w * 0.5 + 0.5;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) return 1.0;
    float zrb = c.w - 1.5 * texelM;
    float ang = ignT(pixel) * 2.0 * PI;
    mat2 rot = mat2(cos(ang), sin(ang), -sin(ang), cos(ang));
    float rL = F.lampPos.w;
    float search = clamp(rL * uvPerM, 2.0 / res, 0.08);
    float bsum = 0.0, nb = 0.0;
    for (int i = 0; i < 12; ++i) {
        float zb = lampLinearDepth(textureLod(uLampShadow, uv + rot * kPoisson[i] * search, 0.0).r);
        if (zb < zrb) { bsum += zb; nb += 1.0; }
    }
    if (nb < 0.5) return 1.0;
    float zb = bsum / nb;
    float pen = rL * (zr - zb) / max(zb, 0.05);            // radius in metres at the receiver
    float r = clamp(pen * uvPerM, 1.5 / res, 0.08);
    float lit = 0.0;
    for (int i = 0; i < 16; ++i) {
        float z = lampLinearDepth(textureLod(uLampShadow, uv + rot * kPoisson[i] * r, 0.0).r);
        lit += z >= zrb ? 1.0 : 0.0;
    }
    return lit / 16.0;
}

// ---- Window as an area light -----------------------------------------------
// Irradiance from a uniformly bright polygon (Lambert's formula), clipped to the
// receiver's upper hemisphere. Returns the form factor * pi (multiply by radiance).
float edgeIntegral(vec3 a, vec3 b, vec3 n) {  // unit vectors
    float c = clamp(dot(a, b), -0.9999, 0.9999);
    float th = acos(c);
    vec3 cr = cross(a, b);
    float l = length(cr);
    return l > 1e-6 ? th * dot(cr / l, n) : 0.0;
}
float polygonIrradianceFactor(vec3 P, vec3 N, vec3 c0, vec3 c1, vec3 c2, vec3 c3) {
    vec3 a = normalize(c0 - P), b = normalize(c1 - P), c = normalize(c2 - P), d = normalize(c3 - P);
    vec4 h = vec4(dot(a, N), dot(b, N), dot(c, N), dot(d, N));
    if (all(greaterThan(h, vec4(0.0))))
        return 0.5 * abs(edgeIntegral(a, b, N) + edgeIntegral(b, c, N) + edgeIntegral(c, d, N) + edgeIntegral(d, a, N));
    if (all(lessThanEqual(h, vec4(0.0)))) return 0.0;
    // Cut at the horizon, edge by edge. A convex outline goes under it once and comes up once; the horizon itself closes
    // the gap. No arrays: a phone would keep them in memory.
    vec3 down = vec3(0.0), up = vec3(0.0);
    float sum = 0.0;
    for (int i = 0; i < 4; ++i) {
        if (h.x > 0.0 || h.y > 0.0) {
            vec3 p = a, q = b;
            if (h.x <= 0.0) p = up = normalize(mix(a, b, h.x / (h.x - h.y)));
            if (h.y <= 0.0) q = down = normalize(mix(a, b, h.x / (h.x - h.y)));
            sum += edgeIntegral(p, q, N);
        }
        vec3 first = a;
        a = b; b = c; c = d; d = first;
        h = h.yzwx;
    }
    return 0.5 * abs(sum + edgeIntegral(down, up, N));
}

bool insideRoom(vec3 P) {
    return all(greaterThan(P, F.roomMin.xyz - 0.02)) && all(lessThan(P, F.roomMax.xyz + 0.02));
}

// Way from P, indoors, to the walls of the room (m). Marches through the cube of the surroundings stop there: the step from a
// wall to the sky behind the window beside it is so large that they passed the edge of the window by.
float wallAhead(vec3 P, vec3 d) {
    vec3 t = (mix(F.roomMin.xyz, F.roomMax.xyz, step(0.0, d)) - P) / mix(d, vec3(1e-5), lessThan(abs(d), vec3(1e-5)));
    return max(min(t.x, min(t.y, t.z)), 0.0);
}
const float kWallDepth = 0.3;  // m, how deep a window opening may be: its side is looked for once

vec3 ambientCube(vec3 n) {
    vec3 n2 = n * n;
    vec3 x = n.x >= 0.0 ? F.ambientCube[0].rgb : F.ambientCube[1].rgb;
    vec3 y = n.y >= 0.0 ? F.ambientCube[2].rgb : F.ambientCube[3].rgb;
    vec3 z = n.z >= 0.0 ? F.ambientCube[4].rgb : F.ambientCube[5].rgb;
    return n2.x * x + n2.y * y + n2.z * z;
}

// ---- Screen-space reflections ------------------------------------------------
// March the reflected ray against the prepass depth, then fetch the colour of the hit
// from last frame's resolved image (reprojected). Returns radiance (rgb, absolute) and
// confidence (a). Only for glossy surfaces; rough ones keep the probe/ambient term.
#ifdef D3_SSR
layout(set = 1, binding = 0) uniform sampler2D uSceneDepth;
layout(set = 1, binding = 6) uniform sampler2D uPrevColor;
vec4 traceSSR(vec3 P, vec3 R, float rough, vec2 pixel) {
    if (!HAS(kHasSsr, F.ssr.x) || rough > 0.6) return vec4(0.0);
    // Glossy blur: jitter the ray inside the GGX lobe width; TAA averages the samples.
    float a2 = rough * rough;
    vec2 xi = vec2(ignT(pixel), ignT(pixel.yx + 17.0));
    vec3 tA = normalize(abs(R.y) < 0.9 ? cross(R, vec3(0, 1, 0)) : cross(R, vec3(1, 0, 0)));
    vec3 tB = cross(R, tA);
    float spread = a2 * 0.9;
    float ph = xi.x * 6.2831853, rr = sqrt(xi.y) * spread;
    R = normalize(R + (tA * cos(ph) + tB * sin(ph)) * rr);
    float nearZ = F.ssr.w;
    int steps = int(F.ssr.y);
    float maxD = F.ssr.z;
    float t = 0.02 + 0.04 * ignT(pixel), dt = 0.04;
    float tPrev = 0.0;
    bool hit = false;
    vec4 c0 = F.viewProj * vec4(P, 1.0), c1 = F.viewProj * vec4(R, 0.0);  // the ray in clip space
    for (int i = 0; i < 64; ++i) {
        if (i >= steps || t > maxD) break;
        vec4 c = c0 + c1 * t;
        if (c.w <= 1e-4) break;
        vec3 ndc = c.xyz / c.w;
        vec2 uv = ndc.xy * 0.5 + 0.5;
        if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) break;
        float ds = textureLod(uSceneDepth, uv, 0.0).r;
        if (ndc.z < ds) {  // reverse-Z: the ray went behind the visible surface
            float zr = nearZ / max(ndc.z, 1e-7), zs = nearZ / max(ds, 1e-7);
            if (zr - zs < 0.10 + 0.08 * t) hit = true;
            break;
        }
        tPrev = t;
        t += dt;
        dt *= 1.12;
    }
    if (!hit) return vec4(0.0);
    // Refine between the last two samples.
    float a = tPrev, b = t;
    for (int k = 0; k < 5; ++k) {
        float m = 0.5 * (a + b);
        vec4 c = c0 + c1 * m;
        vec3 ndc = c.xyz / c.w;
        float ds = textureLod(uSceneDepth, ndc.xy * 0.5 + 0.5, 0.0).r;
        if (ndc.z < ds) b = m; else a = m;
    }
    vec3 Q = P + R * b;
    vec4 pc = F.prevViewProj * vec4(Q, 1.0);
    vec2 puv = pc.xy / pc.w * 0.5 + 0.5;
    if (any(lessThan(puv, vec2(0.0))) || any(greaterThan(puv, vec2(1.0)))) return vec4(0.0);
    vec3 col = textureLod(uPrevColor, puv, 0.0).rgb / max(E.exposure, 1e-12);
    vec2 e = min(puv, 1.0 - puv);
    float w = smoothstep(0.0, 0.08, min(e.x, e.y)) * (1.0 - smoothstep(maxD * 0.6, maxD, b)) *
              (1.0 - smoothstep(0.35, 0.6, rough));
    return vec4(col, w);
}
// The same for a surface that mirrors the share `spec` of the light. With few steps (phones) a ray that could change the
// picture by less than 2 % of what it finds is not marched; up to 4 % it fades in.
vec4 traceSSR(vec3 P, vec3 R, float rough, vec2 pixel, vec3 spec) {
    if (F.ssr.y > 24.0) return traceSSR(P, R, rough, pixel);
    float seen = smoothstep(0.02, 0.04, max(spec.r, max(spec.g, spec.b)) * (1.0 - smoothstep(0.35, 0.6, rough)));
    if (seen <= 0.0) return vec4(0.0);
    vec4 r = traceSSR(P, R, rough, pixel);
    return vec4(r.rgb, r.a * seen);
}
#endif

vec3 skyLut(vec3 d) { return textureLod(uSkyLut, skyLutUv(d), 0.0).rgb * 1000.0 + F.nightSky.rgb; }

#ifdef D3_FLUX
#include "flux.glsl"
#endif

#ifdef D3_ROOM_MIRROR
vec3 roomMirror(vec3 P, vec3 R);  // what a smooth surface at P sees in direction R indoors (cd/m2); written by the shader
#endif

// Full shading in absolute units (cd/m2). Caller applies pre-exposure.
vec3 shade(Surface s, vec2 pixel, float ao) {
    vec3 col = s.emission;
    bool inside = insideRoom(s.P);
    float NoV = max(dot(s.N, s.V), 1e-4);
    vec3 f0 = mix(vec3(0.04), s.albedo, s.metal);
    vec2 ab = envBRDFApprox(NoV, s.rough);
    vec3 specAmb = f0 * ab.x + ab.y;
    vec3 diffAlb = (1.0 - s.metal) * s.albedo;

    // Sun
    vec3 L = F.sunDir.xyz;
    if (L.y > -0.02 && dot(s.N, L) > 0.0) {
#ifdef D3_RT_SHADOW_MASK
        // Ray-traced sun visibility of this very pixel (written before the main pass).
        float sh = HAS(kHasRtShadow, F.rt.x) ? texelFetch(uRtShadow, ivec2(pixel), 0).r : sunShadow(s.P, s.N, pixel);
#else
        float sh = sunShadow(s.P, s.N, pixel);
#endif
        vec3 E = F.sunIlluminance.rgb * (inside ? F.windowMin.w : 1.0);
        // Minimum roughness from the sun's angular size keeps highlights physical.
        float aMin = F.sunDir.w;
        col += brdfDirect(s, L, aMin) * E * sh;
    } else if (L.y > -0.02 && s.transmission > 0.0) {
        // Sun on the back of a thin sheet: test the shadow on the lit side, emit the
        // transmitted part diffusely (tinted twice by the fibres: albedo^1 is enough here).
        float sh = sunShadow(s.P - s.N * 0.004, -s.N, pixel);
        vec3 E = F.sunIlluminance.rgb * (inside ? F.windowMin.w : 1.0) * max(0.0, -dot(s.N, L));
        col += s.albedo / PI * s.transmission * E * sh;
    }

#ifdef D3_FLUX
    // Light from surfaces and from the sky, both from the volume; beyond it the open air.
    {
        vec3 R = reflect(-s.V, s.N);
        vec3 lit, glossy;
        // A rough surface mirrors from around its normal, not from R: the light read for the diffuse part serves both.
        bool gloss = s.rough < F.fluxInfo.w;
        float known = fluxLight(s.P, s.N, s.V, R, gloss, lit, glossy);
        if (!gloss) glossy = lit;
        vec3 far = inside ? F.indirect.rgb : ambientCube(s.N);
        vec3 farR = inside ? F.indirect.rgb / PI : skyLut(normalize(vec3(R.x, max(R.y, 0.01), R.z)));
        vec3 E = mix(far, lit, known);
        // Outdoors a glossy surface keeps the sky's own picture: a cell knows only a cosine average.
        vec3 envSpec = inside ? mix(farR, glossy / PI, known) : farR;
#ifdef D3_SSR
        vec4 rr = traceSSR(s.P, R, s.rough, pixel, specAmb);
        envSpec = mix(envSpec, rr.rgb, rr.a);
#endif
        if (s.transmission > 0.0) { known = fluxLight(s.P, -s.N, -s.V, R, false, lit, glossy); E += mix(far, lit, known) * s.transmission; }
        col += (diffAlb / PI * E + specAmb * envSpec) * ao;
    }
#else
    if (inside) {
        // Sky (and ground) seen through the window, as a polygon light.
        if (HAS(kHasWindow, F.windowRadiance.w)) {
            vec3 a = F.windowMin.xyz, b = F.windowMax.xyz;
            float ff = polygonIrradianceFactor(s.P, s.N, vec3(a.x, a.y, a.z), vec3(b.x, a.y, a.z),
                                               vec3(b.x, b.y, a.z), vec3(a.x, b.y, a.z));
            vec3 Ew = F.windowRadiance.rgb * F.windowMax.w * ff;
            col += diffAlb / PI * Ew * mix(1.0, ao, 0.6);
            if (s.transmission > 0.0) {
                // Sky through the window lighting the back of a thin sheet (blinds, sheers).
                float fb = polygonIrradianceFactor(s.P, -s.N, vec3(a.x, a.y, a.z), vec3(b.x, a.y, a.z),
                                                   vec3(b.x, b.y, a.z), vec3(a.x, b.y, a.z));
                col += diffAlb / PI * F.windowRadiance.rgb * F.windowMax.w * fb * s.transmission;
            }
        }
        // Interreflected light: uniform estimate from the split-flux method.
#ifdef D3_ROOM_MIRROR
        vec3 envSpec = roomMirror(s.P, reflect(-s.V, s.N));
#else
        vec3 envSpec = F.indirect.rgb / PI;
#endif
#ifdef D3_SSR
        vec4 rr = traceSSR(s.P, reflect(-s.V, s.N), s.rough, pixel, specAmb);
        envSpec = mix(envSpec, rr.rgb, rr.a);
#endif
        col += (diffAlb / PI * F.indirect.rgb * (1.0 + s.transmission) + specAmb * envSpec) * ao;
    } else {
        col += diffAlb / PI * ambientCube(s.N) * ao;
        vec3 R = reflect(-s.V, s.N);
        R.y = max(R.y, 0.01);
        vec3 envSpec = skyLut(normalize(R));
#ifdef D3_SSR
        vec4 rr = traceSSR(s.P, reflect(-s.V, s.N), s.rough, pixel, specAmb);
        envSpec = mix(envSpec, rr.rgb, rr.a);
#endif
        col += specAmb * envSpec * ao;
    }
#endif

    // Lamp: sphere light, representative-point widening of the lobe (Karis 2013).
    if (HAS(kHasLamp, F.lampIntensity.w)) {
        vec3 d = F.lampPos.xyz - s.P;
        float dist2 = max(dot(d, d), 1e-4);
        vec3 Ld = d * inversesqrt(dist2);
        float aMin = clamp(F.lampPos.w / sqrt(dist2), 0.0, 1.0);
        // Flat ceiling fixture: Lambertian disk, intensity I0 cos(theta) along its axis.
        float emitCos = F.lampDir.w > 0.5 ? max(0.0, dot(-Ld, F.lampDir.xyz)) : 1.0;
        vec3 E = F.lampIntensity.rgb * emitCos / dist2;
        if (emitCos > 0.0 && dot(s.N, Ld) > 0.0) col += brdfDirect(s, Ld, aMin) * E * lampShadow(s.P, s.N, pixel);
    }
    return col;
}

#endif
