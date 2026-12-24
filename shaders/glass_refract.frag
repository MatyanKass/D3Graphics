#version 450
#extension GL_GOOGLE_include_directive : require
// Solid glass without ray tracing: refraction at both surfaces of a closed mesh.
//
//   1. The eye ray is bent at the front surface (Snell, exact Fresnel).
//   2. Where it leaves the glass comes from a picture of the back faces (depth + normal): guess a
//      length, look up the back face at that screen position, intersect with its plane, repeat.
//      Newton's method on the depth picture; exact for flat and for smooth convex shapes, so a ball
//      shows its inverted picture and a prism its deviation. Total reflection inside goes round once.
//   3. The leaving ray is looked up in the lit opaque frame by fixed-point steps on its depth.
//      Off the screen, turned back, or hidden behind something in front of the glass: a small cube
//      map drawn around the glass, corrected for parallax with the distance kept in its alpha.
//   4. Frosted glass reads the frame's mip pyramid at the width of the scattered cone, which grows with
//      the distance behind the glass: what touches it stays sharp.
//
// Two layers: the nearest glass surfaces (near) are drawn last and read a frame that already holds
// the glass and water behind them (far; below ultra glass_far.frag has blended it in, at half the price of all glass). Known ideas: C. Wyman, "An approximate image-space approach
// for interactive refraction", SIGGRAPH 2005 (back-face depth and normals); screen-space refraction in
// general, e.g. https://gamedev.net/shaderlab/52-screen-space-refraction/ . The solver, the mirrored
// third normal and the fall back to a parallax-corrected cube are our own arrangement.
//
// Quality (specialisation constant): 1 phone, 2 high, 3 ultra.
#define D3_FRAGMENT_DERIVATIVES
#define D3_SSR
layout(constant_id = 0) const int kQuality = 2;
#include "lighting.glsl"
#include "materials.glsl"
#include "water.glsl"
#include "glass_optics.glsl"

layout(location = 0) in vec3 vWorld;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec2 vUv;
layout(location = 3) flat in uint vMaterial;
layout(push_constant) uniform Push {
    mat4 model;
    uint material;
    uint flags;  // bit 0: draw the far layer instead of the near one
} pc;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 11) uniform sampler2D uScene;       // lit frame behind this layer, pre-exposed, with mips
layout(set = 1, binding = 1) uniform sampler2D uBackNormal;   // view-space normal xy of the back faces of this layer
layout(set = 1, binding = 2) uniform sampler2D uBackDepth;    // their depth (reverse-Z, 0 = none)
layout(set = 1, binding = 3) uniform sampler2D uFrontDepth;   // nearest glass front faces
layout(set = 1, binding = 4) uniform samplerCube uProbe;      // rgb pre-exposed radiance, a distance (m)
layout(set = 1, binding = 5) uniform samplerCube uProbeOld;   // the cube before it, for some frames

const int kExitSteps = kQuality >= 3 ? 3 : 2;
const int kSceneSteps = kQuality >= 3 ? 4 : (kQuality == 2 ? 3 : 2);
const int kProbeSteps = kQuality >= 2 ? 7 : 5;
const float kProbeGrow = kQuality >= 2 ? 2.8 : 4.0;
const int kProbeHalvings = 4;
const int kTaps = kQuality >= 3 ? 12 : (kQuality == 2 ? 8 : 4);  // frosted glass only

vec3 viewForward() { return -vec3(F.view[0][2], F.view[1][2], F.view[2][2]); }
float linearDepth(float d) { return d > 1e-7 ? F.ssr.w / d : 1e5; }  // m along the view axis; sky: far
vec3 worldAt(vec2 uv, float d) {
    vec4 w = F.invViewProj * vec4(uv * 2.0 - 1.0, d, 1.0);
    return w.xyz / w.w;
}
bool project(vec3 p, out vec2 uv) {
    vec4 c = F.viewProj * vec4(p, 1.0);
    uv = c.xy / max(c.w, 1e-5) * 0.5 + 0.5;
    return c.w > 1e-3;
}
// Pictures of the glass hold this frame only inside the box that was drawn.
float glassDepth(sampler2D pic, vec2 uv) {
    vec2 p = uv * F.screen.xy - F.rtRect.xy;
    return all(greaterThanEqual(p, vec2(0.0))) && all(lessThan(p, F.rtRect.zw)) ? textureLod(pic, uv, 0.0).r : 0.0;
}
vec3 backNormal(vec2 uv) {
    vec2 n = textureLod(uBackNormal, uv, 0.0).rg;
    vec3 nv = vec3(n, -sqrt(max(0.0, 1.0 - dot(n, n))));  // back faces look away from the eye
    return normalize(transpose(mat3(F.view)) * nv);
}

// While a new cube takes over, each pixel picks one of the two; TAA makes a blend of it.
bool gOldProbe = false;
vec3 probeCentre() { return gOldProbe ? F.probeOther.xyz : F.glassProbe.xyz; }
vec4 probeTexel(vec3 q, float lod) { return gOldProbe ? textureLod(uProbeOld, q, lod) : textureLod(uProbe, q, lod); }

// ---- What a ray that left the glass sees, pre-exposed ---------------------------------------
// Where probeRadiance() ended: distance along the ray (m), and how much of the answer is from the frame.
float gProbeT = 0.0, gProbeScreen = 0.0;
// The surroundings from the cube. tan of the cone half width `cone` blurs (frosted glass).
vec3 probeRadiance(vec3 P, vec3 d, float cone) {
    gProbeT = 1e4;
    gProbeScreen = 0.0;
    if (F.glassProbe.w < 0.5) return (insideRoom(P) ? F.indirect.rgb / PI : skyLut(d)) * E.exposure;
    // Parallax: walk along the ray in growing steps until it passes behind the surface the cube holds in that
    // direction, then halve the last step. Solving for the distance by iteration instead jumps between a table
    // next to the glass and the wall behind it.
    vec3 r = P - probeCentre();
    float texel = 1.5708 / float(textureSize(uProbe, 0).x);
    float lod = cone > 0.0 ? max(log2(2.0 * cone / texel), 0.0) : 0.0;
    // g: how far behind the surface (m). A crossed surface has g near 0 on both sides of a short step; a jump means that
    // the ray passes behind the edge of something nearer to the cube's centre, e.g. a thin rim: walk on.
    float lo = 0.0, hi = 0.03, gLo = -0.01;
    vec4 found = vec4(0.0);  // the last bracket: near and far end, g at both
    bool hit = false, any = false, behindEdge = false;
    for (int i = 0; i < kProbeSteps && !hit; ++i) {
        vec3 q = r + d * hi;
        float g = length(q) - probeTexel(q, lod).a;
        if (g < 0.0) {
            gLo = g;
            behindEdge = false;
        } else if (!behindEdge) {
            vec4 k = vec4(lo, hi, gLo, g);
            for (int j = 0; j < kProbeHalvings; ++j) {
                float mid = 0.5 * (k.x + k.y);
                vec3 qm = r + d * mid;
                float gm = length(qm) - probeTexel(qm, lod).a;
                if (gm >= 0.0) k.yw = vec2(mid, gm); else k.xz = vec2(mid, gm);
            }
            hit = k.w - k.z < 3.0 * (k.y - k.x) + 0.02;
            if (hit || !any) found = k;
            any = true;
            behindEdge = !hit;
        }
        lo = hi;
        hi *= kProbeGrow;
    }
    if (behindEdge) hit = true;  // it never came out again: what hides it will do
    vec3 q = d;                  // nothing on the way: far, no parallax
    // A straight line between the ends finds a smooth surface; at a jump in depth it stays inside the bracket.
    if (hit) {
        gProbeT = mix(found.x, found.y, clamp(found.z / min(found.z - found.w, -1e-6), 0.0, 1.0));
        q = r + d * gProbeT;
    }
    vec4 c = probeTexel(q, lod);
    // A point that the camera sees as well: the frame has it sharper and with all its light. This serves the
    // rays that turn back towards the eye, e.g. through the lower half of a ball on a table.
    vec2 uv;
    // Not where glass is drawn over it.
    if (hit && cone < 0.02 && project(probeCentre() + q, uv) && all(equal(uv, clamp(uv, 0.0, 1.0))) && glassDepth(uFrontDepth, uv) <= 0.0) {
        float want = dot(probeCentre() + q - F.camPos.xyz, viewForward());
        float w = 1.0 - smoothstep(0.04, 0.1, abs(linearDepth(textureLod(uSceneDepth, uv, 0.0).r) - want) / want);
        vec2 e = min(uv, 1.0 - uv);
        w *= smoothstep(0.0, 0.012, min(e.x, e.y));
        gProbeScreen = w;
        if (w > 0.0) c.rgb = mix(c.rgb, textureLod(uScene, uv, 0.0).rgb, w);
    }
    // The sun disk is not in the cube (a texel is far wider): add it for polished glass.
    if (cone < 0.02 && c.a > 5e3) {
        float r0 = F.sunDir.w, cosA = dot(d, F.sunDir.xyz);
        if (cosA > cos(r0) && F.sunDir.y > -r0) c.rgb += min(F.sunIlluminance.rgb / (PI * r0 * r0) * E.exposure, vec3(60000.0));
    }
    return c.rgb;
}

// The same for little weight: three reads, the distance found by iteration. Wrong at jumps in depth.
vec3 probeQuick(vec3 P, vec3 d, float cone) {
    vec3 r = P - probeCentre();
    float lod = cone > 0.0 ? max(log2(2.0 * cone / 1.5708 * float(textureSize(uProbe, 0).x)), 0.0) : 0.0;
    float b = dot(r, d), c = dot(r, r), a = probeTexel(d, lod).a;
    vec3 q = r + d * max(sqrt(max(b * b - c + a * a, 0.0)) - b, 0.0);
    a = probeTexel(q, lod).a;
    return probeTexel(r + d * max(sqrt(max(b * b - c + a * a, 0.0)) - b, 0.0), lod).rgb;
}

// A neighbouring ray, one colour of it, at the distance that probeRadiance() has just found for another one.
float probeBeside(vec3 P, vec3 d, int ch) {
    float c = probeTexel(P - probeCentre() + d * gProbeT, 0.0)[ch];
    vec2 uv;
    if (gProbeScreen > 0.0 && project(P + d * gProbeT, uv)) c = mix(c, textureLod(uScene, clamp(uv, vec2(0.001), vec2(0.999)), 0.0)[ch], gProbeScreen);
    return c;
}

// The frame at the place where the ray P + d t meets the visible scene. `ok`: how far that is to be
// trusted, 0..1; `t`: the distance found (m).
vec3 sceneRadiance(vec3 P, vec3 d, float cone, out float ok, out float t, out vec2 uvHit) {
    vec3 f = viewForward();
    float wP = dot(P - F.camPos.xyz, f), vd = dot(d, f);
    ok = 0.0;
    t = 1.0;
    uvHit = gl_FragCoord.xy * F.screen.zw;
    if (vd < 0.05) return vec3(0.0);  // turned back towards the eye: not on the screen
    float ds = linearDepth(textureLod(uSceneDepth, uvHit, 0.0).r);
    t = max(ds - wP, 0.0) / vd;
    float err = 0.0;
    for (int i = 0; i < kSceneSteps; ++i) {
        if (!project(P + d * t, uvHit)) return vec3(0.0);
        ds = linearDepth(textureLod(uSceneDepth, clamp(uvHit, vec2(0.001), vec2(0.999)), 0.0).r);
        float tn = max(ds - wP, 0.0) / vd;
        err = abs(tn - t);
        t = i == 0 ? tn : 0.5 * (t + tn);  // damped: grazing floors overshoot
    }
    if (!project(P + d * t, uvHit)) return vec3(0.0);
    vec2 e = min(uvHit, 1.0 - uvHit);
    ok = smoothstep(0.0, 0.012, min(e.x, e.y));
    // Something in front of the glass covers the spot, or the steps did not settle (the ray passes behind an edge).
    if (ds < wP - 0.002 * wP) ok = 0.0;
    ok *= 1.0 - smoothstep(0.15, 0.5, err / (t + 0.02));
    if (ok <= 0.0) return vec3(0.0);
    if (cone <= 0.0) return textureLod(uScene, uvHit, 0.0).rgb;
    // Cone width in pixels at the hit; the mips do most of the blur, a few turned taps hide their squares.
    float focal = 0.5 * F.screen.y * length(vec3(F.viewProj[0][1], F.viewProj[1][1], F.viewProj[2][1]));
    float rpx = cone * t * focal / max(ds, 0.05);
    // Samples on a sunflower over the disk. One sample of a coarse mip would do for a still picture, but its texels stay
    // where they are while the picture slides over them: it pulses. Phones: a fixed pattern; others turn it for TAA.
    float a = kQuality >= 2 ? ignT(gl_FragCoord.xy) * 6.2831853 : 0.6;
    float lod = log2(max(rpx * (kTaps > 4 ? 0.7 : 1.0), 1.0));
    vec3 sum = vec3(0.0);
    for (int i = 0; i < kTaps; ++i) {
        float ph = a + 2.3999632 * float(i), rr = sqrt((float(i) + 0.5) / float(kTaps)) * rpx;
        vec2 o = vec2(cos(ph), sin(ph)) * rr * F.screen.zw;
        sum += textureLod(uScene, clamp(uvHit + o, vec2(0.001), vec2(0.999)), lod).rgb;
    }
    return sum / float(kTaps);
}
vec3 behind(vec3 P, vec3 d, float cone) {
    float ok, t;
    vec2 uv;
    vec3 c = sceneRadiance(P, d, cone, ok, t, uv);
    return ok > 0.99 ? c : mix(probeRadiance(P, d, cone), c, ok);
}

// Way of a ray through the tank's water, from P just inside a wall in direction d (both in the water). Bottom and surface
// reflect a flat ray totally, so between them it runs on; unfolded, that is one straight line, and the number of folds says
// at which height, and whether up or down, it meets the next wall. There it leaves, or is reflected totally as well. The
// surface counts as flat at the level above P. Changes P and d to where it is outside; returns the share
// that the water, the way out into the air and the glass there (`pane`: its absorption times its thickness) let through.
vec3 waterWay(vec3 pane, inout vec3 P, inout vec3 d) {
    mat3 M = mat3(Wt.toWorld);
    vec3 p = transpose(M) * (P - Wt.toWorld[3].xyz), v = transpose(M) * d;
    v = mix(v, vec3(1e-5), lessThan(abs(v), vec3(1e-5)));
    vec2 n = Wt.size.zw, wall = 0.5 * Wt.size.xy;
    float h = max(waterH(ivec2((p.xz / Wt.size.xy + 0.5) * (n - 1.0))), 1e-3), way = 0.0;
    const float nw = kWaterIor.x;
    vec3 o = v;
    float cosOut = 0.0;  // to the face it leaves by, in the air; 0: it never did
    for (int i = 0; i < 3; ++i) {
        vec2 side = max((sign(v.xz) * wall - p.xz) / v.xz, 0.0);
        float t = min(side.x, side.y);
        float ty = max(((v.y > 0.0 ? h : 0.0) - p.y) / v.y, 0.0);
        vec2 flat2 = v.xz * nw;
        if (ty < t && dot(flat2, flat2) < 1.0) {  // steep: out through the bottom or the surface
            p += v * ty;
            way += ty;
            cosOut = sqrt(1.0 - dot(flat2, flat2));
            o = vec3(flat2.x, sign(v.y) * cosOut, flat2.y);
            break;
        }
        float y = p.y + v.y * t, k = floor(y / h);
        y -= k * h;
        if (mod(k, 2.0) > 0.5) { y = h - y; v.y = -v.y; }
        p = vec3(p.x + v.x * t, y, p.z + v.z * t);
        way += t;
        bool alongX = side.x < side.y;
        vec2 across = (alongX ? v.yz : v.xy) * nw;
        float c2 = 1.0 - dot(across, across);
        float c = sqrt(max(c2, 0.0));
        o = alongX ? vec3(sign(v.x) * c, across) : vec3(across, sign(v.z) * c);
        if (c2 > 0.0) { cosOut = c; break; }
        if (alongX) v.x = -v.x; else v.z = -v.z;
    }
    P = Wt.toWorld[3].xyz + M * p;
    d = M * o;
    vec3 T = exp(-Wt.absorb.rgb * way);
    if (cosOut <= 0.0) return T;
    // Snell at flat, parallel faces: the glass between does not change the angles.
    float cosIn = sqrt(1.0 - (1.0 - cosOut * cosOut) / (nw * nw)), cosT;
    float cosPane = sqrt(1.0 - (1.0 - cosOut * cosOut) / (1.52 * 1.52));
    return T * exp(-pane / cosPane) * (1.0 - fresnelExact(cosIn, nw, cosT));
}
// Newton's method on the back faces: where P + d t leaves the glass. uv, z: first guess in the picture.
// Returns the distance between the last two answers (m).
float leaveBack(vec3 P, vec3 d, float tMax, float z, inout vec2 uv, inout float t, inout vec3 N) {
    vec3 S = worldAt(uv, z);
    float err = 1e3;
    for (int i = 0;; ++i) {
        vec3 nb = backNormal(uv);
        float dn = dot(d, nb);
        float tn = clamp(dn > 0.08 ? dot(S - P, nb) / dn : distance(S, P), 1e-4, tMax);
        err = abs(tn - t);
        t = tn;
        N = nb;
        if (i == kExitSteps) break;
        vec2 q;
        if (!project(P + d * t, q)) break;
        z = glassDepth(uBackDepth, q);
        if (z <= 0.0) {  // past the outline: half way back
            q = mix(uv, q, 0.5);
            z = glassDepth(uBackDepth, q);
            if (z <= 0.0) break;
        }
        uv = q;
        S = worldAt(uv, z);
    }
    return err;
}
// The same through a face that looks at the eye: only its depth is kept, the plane comes from neighbours.
bool leaveFront(vec3 P, vec3 d, float tGuess, out float t, out vec3 N) {
    t = tGuess;
    N = d;
    bool ok = false;
    for (int i = 0; i < max(kExitSteps, 2); ++i) {
        vec2 q;
        if (!project(P + d * t, q)) return false;
        float z = glassDepth(uFrontDepth, q);
        float zx = glassDepth(uFrontDepth, q + vec2(F.screen.z, 0.0)), zy = glassDepth(uFrontDepth, q + vec2(0.0, F.screen.w));
        if (min(z, min(zx, zy)) <= 0.0) return false;
        vec3 S = worldAt(q, z);
        vec3 n = normalize(cross(worldAt(q + vec2(F.screen.z, 0.0), zx) - S, worldAt(q + vec2(0.0, F.screen.w), zy) - S));
        if (dot(n, F.camPos.xyz - S) < 0.0) n = -n;
        float dn = dot(d, n);
        if (dn < 0.08) return false;
        float tn = dot(S - P, n) / dn;
        if (tn < 1e-4) return false;
        ok = abs(tn - t) < 0.1 * tn + 1e-3;
        t = tn;
        N = n;
    }
    return ok;
}

// Phones: looked at from the front, glass mirrors 4 to 8 % of the light, too little to show where exactly it comes from.
bool littleLight(float share) { return kQuality < 3 && share < 0.08 && F.glassProbe.w > 0.5; }

void main() {
    ivec2 px = ivec2(gl_FragCoord.xy);
    gOldProbe = ignT(gl_FragCoord.xy) < F.probeOther.w;
    vec3 V = normalize(F.camPos.xyz - vWorld);
    vec3 N = normalize(vNormal);
    bool wet = insideWater(vWorld + N * 1e-3);  // glass under water is drawn before the water
    float zFront = texelFetch(uFrontDepth, px, 0).r;
    bool isNear = !wet && gl_FragCoord.z >= zFront * (1.0 - 2e-6);
    if (isNear == ((pc.flags & 1u) != 0u)) discard;

    vec3 albedo, emission;
    float rough, metal;
    evalMaterialUv(vMaterial, vWorld, vUv, N, albedo, rough, metal, emission);  // patterned glass: normal map
    float NoV = dot(N, V);
    if (NoV < 0.02) N = normalize(N + V * (0.02 - NoV));  // interpolated normals at the rim
    vec2 ndV = materialIor(vMaterial);
    vec3 absorb = materialAbsorption(vMaterial);
    float n0 = wet ? kWaterIor.x : 1.0, n = ndV.x;
    float cosI = clamp(dot(N, V), 0.0, 1.0), cosT;
    float R1 = fresnelExact(cosI, n0 / n, cosT);
    vec3 P0 = vWorld;
    vec3 d1 = refract(-V, N, n0 / n);
    // Frosted: slope spread of the two rough surfaces times the bend per unit of slope.
    float cone = rough > 0.05 ? 1.414 * (n - 1.0) * rough * rough : 0.0;

    // ---- the way through the glass
    vec3 N1 = -N;
    float t1 = kThinGlassThickness / max(cosT, 0.2);  // open mesh: a thin sheet
    vec2 uv1 = gl_FragCoord.xy * F.screen.zw;
    float zb = texelFetch(uBackDepth, px, 0).r;
    if (zb > 0.0 && zb < gl_FragCoord.z) leaveBack(P0, d1, 4.0 * distance(worldAt(uv1, zb), P0) + 0.01, zb, uv1, t1, N1);
    vec3 P1 = P0 + d1 * t1;
    float n2 = insideWater(P1 + d1 * 2e-3) ? kWaterIor.x : 1.0;
    vec3 A = exp(-absorb * t1);

    // ---- leaving the glass
    float cos1 = clamp(dot(d1, N1), 0.02, 1.0), cos2;
    float R2 = fresnelExact(cos1, n / n2, cos2);
    // The part reflected inside comes out at a third point, whose normal is the first one mirrored about the
    // second: exact for a ball and for a slab, a guess for anything else.
    vec3 N2 = 2.0 * dot(N, N1) * N1 - N;
    vec3 trans = vec3(0.0);
    vec3 dIn = reflect(d1, N1);
    vec3 dBack = refract(dIn, -N2, n / n0);
    if (dot(dBack, dBack) < 0.5 || dot(dIn, N2) <= 0.0) dBack = dIn;
    if (R2 < 1.0 && n2 > 1.01) {
        // Into the water. Glass and water already drawn stand in the frame where the ray looks for the things behind
        // them, so what lies there comes from the cube.
        vec3 Pw = P1, dw = refract(d1, -N1, n / n2);
        vec3 w = waterWay(absorb * kThinGlassThickness, Pw, dw);
        float ok, tHit;
        vec2 uv;
        vec3 c = sceneRadiance(Pw, dw, cone, ok, tHit, uv);
        if (glassDepth(uFrontDepth, uv) > 0.0) ok = 0.0;
        trans = (ok > 0.99 ? c : mix(probeRadiance(Pw, dw, cone), c, ok)) * w * A * (1.0 - R2);
    } else if (R2 < 1.0) {
        vec3 d2 = refract(d1, -N1, n / n2);
        float ok, tHit;
        vec2 uv;
        vec3 c = sceneRadiance(P1, d2, cone, ok, tHit, uv);
        vec3 pr = ok > 0.99 ? c : probeRadiance(P1, d2, cone);
        if (kQuality >= 2 && ndV.y > 0.0 && cone == 0.0) {
            // Colour fringes: red and blue bend at both surfaces with their own index and end at the distance
            // that green found. One more read each.
            for (int k = 0; k < 2; ++k) {
                int ch = k * 2;
                float nc = iorAt(ndV, ch) / iorAt(ndV, 1) * n;
                vec3 a = refract(-V, N, n0 / nc);
                float dn = max(dot(a, N1), 0.05);
                vec3 q = P0 + a * (dot(P1 - P0, N1) / dn);
                vec3 dc = refract(a, -N1, nc / n2);
                if (dot(dc, dc) < 0.5) continue;
                vec2 uc;
                if (ok > 0.0 && project(q + dc * tHit, uc)) c[ch] = textureLod(uScene, clamp(uc, vec2(0.001), vec2(0.999)), 0.0)[ch];
                if (ok <= 0.99) pr[ch] = kQuality < 3 && F.glassProbe.w > 0.5 ? probeBeside(q, dc, ch) : probeRadiance(q, dc, 0.0)[ch];
            }
        }
        trans = mix(pr, c, ok) * A * (1.0 - R2);
        if (kQuality >= 2 && R2 > 0.01) {
            vec3 Pb = P1 + dIn * t1;
            trans += (littleLight(R2) ? probeQuick(Pb, dBack, cone) : probeRadiance(Pb, dBack, cone)) * A * A * R2;
        }
    } else if (wet) {
        // The tank's bottom seen from above: an eye ray that came in through the surface always leaves below.
        vec3 l = transpose(mat3(Wt.toWorld)) * (P0 - Wt.toWorld[3].xyz);
        float h = waterH(ivec2((l.xz / Wt.size.xy + 0.5) * (Wt.size.zw - 1.0)));
        trans = behind(P0, -V, cone) * exp(-Wt.absorb.rgb * max(h - l.y, 0.0) / max(abs(dot(V, Wt.toWorld[1].xyz)), 0.05)) * A * A;
    } else {
        // All of it stays inside, so the third point matters: look for it. Total reflection there too: give up
        // and let the ray out unbent.
        float t2 = t1;
        {
            vec3 Ps = P1 + dIn * 1e-4, Nx;
            float tx = 0.25 * t1;
            vec2 q;
            bool found = leaveFront(Ps, dIn, 0.5 * t1, tx, Nx);
            if (!found && project(Ps + dIn * 0.5 * t1, q)) {
                float z = glassDepth(uBackDepth, q);
                tx = t1;
                found = z > 0.0 && leaveBack(Ps, dIn, 4.0 * t1 + 0.01, z, q, tx, Nx) < 0.1 * tx + 1e-3 && dot(dIn, Nx) > 0.08;
            }
            if (found) {
                t2 = tx;
                dBack = refract(dIn, -Nx, n / n0);
                if (dot(dBack, dBack) < 0.5) dBack = dIn;
            }
        }
        trans = behind(P1 + dIn * t2, dBack, cone) * A * exp(-absorb * t2);
    }
    trans *= 1.0 - R1;

    // ---- reflection at the front surface: surroundings, sun and lamp
    vec3 Rd = reflect(-V, N);
    float coneR = rough > 0.05 ? rough * rough : 0.0;
    vec3 env = littleLight(R1) ? probeQuick(P0, Rd, coneR) : probeRadiance(P0, Rd, coneR);
    if (kQuality >= 2 && !littleLight(R1)) {
        vec4 rr = traceSSR(P0, Rd, rough, gl_FragCoord.xy);
        env = mix(env, rr.rgb * E.exposure, rr.a);
    }
    Surface s;
    s.P = P0; s.N = N; s.V = V;
    s.albedo = vec3(0.0); s.rough = max(rough, 0.04); s.metal = 0.0; s.emission = vec3(0.0); s.transmission = 0.0;
    vec3 spec = vec3(0.0);
    vec3 L = F.sunDir.xyz;
    if (L.y > -0.02 && dot(N, L) > 0.0)
        spec += brdfDirect(s, L, F.sunDir.w) * F.sunIlluminance.rgb * (insideRoom(P0) ? F.windowMin.w : 1.0) * sunShadow(P0, N, gl_FragCoord.xy);
    if (F.lampIntensity.w > 0.5) {
        vec3 dl = F.lampPos.xyz - P0;
        float d2l = max(dot(dl, dl), 1e-4);
        vec3 Ld = dl * inversesqrt(d2l);
        float emitCos = F.lampDir.w > 0.5 ? max(0.0, dot(-Ld, F.lampDir.xyz)) : 1.0;
        if (emitCos > 0.0 && dot(N, Ld) > 0.0)
            spec += brdfDirect(s, Ld, clamp(F.lampPos.w / sqrt(d2l), 0.0, 1.0)) * F.lampIntensity.rgb * emitCos / d2l;
    }
    // brdfDirect uses Schlick with F0 = 0.04: rescale to the exact value.
    vec3 refl = env * R1 + spec * (R1 / mix(0.04, 1.0, pow(1.0 - cosI, 5.0))) * E.exposure;
    outColor = vec4(forFrame(min(refl + trans, vec3(60000.0)), gl_FragCoord.xy), 1.0);
}
