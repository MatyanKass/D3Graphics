#version 450
#extension GL_GOOGLE_include_directive : require
// d3graphics2d wedge method: the light a wedge (or a single ray) leaves in one pixel.
//
// Haze wedge: rays A (a0 -> a1) and B (b0 -> b1) bound a family of straight rays
// P(s, t) = mix(A(s), B(s), t). Each ray carries its weight per unit length, so the light
// per area is weight / (width across the rays). The pixel collects that density over its
// footprint, modelled across the rays as a 1 px tent (the Wu filter of the ray method):
// coverage = T(x) - T(x - w) for a wedge [0, w] wide, x = the pixel's offset across.
// When the wedge is thinner than a pixel this becomes exactly a filtered line of the same
// energy, so foci and single rays need no special case.
// Bevel wedge: the glint strip of opaque shapes (deposit_bevel of the ray method) between
// the hits of A and B: density / chord length, the same tent along the chord.
#define G2D_RASTER
#include "g2d_common.glsl"

layout(location = 0) flat in vec4 r0;
layout(location = 1) flat in vec4 r1;
layout(location = 2) flat in vec4 r2;
layout(location = 3) flat in vec4 r3;
layout(location = 0) out vec4 outLight;

// Integral of the tent max(0, 1 - |z|) from -inf to z.
float tent_cdf(float z) {
    z = clamp(z, -1.0, 1.0);
    return z < 0.0 ? 0.5 * (z + 1.0) * (z + 1.0) : 1.0 - 0.5 * (1.0 - z) * (1.0 - z);
}
// Light fraction of a band [x0, x0 + w] seen by a tent at 0, divided by w (density).
float band_density(float x0, float w) {
    if (w < 1e-3) return max(0.0, 1.0 - abs(x0 + 0.5 * w));
    return (tent_cdf(-x0) - tent_cdf(-x0 - w)) / w;
}

vec4 mask_at(vec2 frag) {
    int fx = min(int(frag.x * float(pc.div)), pc.out_size.x - 1);
    int fy = min(int(frag.y * float(pc.div)), pc.out_size.y - 1);
    return mask[fy * pc.out_size.x + fx];
}

// Raised relief under the pixel lit by grazing light travelling along d (world): the
// relief_shade of g2d_trace.comp, from the per-pixel data of g2d_relief.comp.
vec3 relief(vec2 frag, vec2 d) {
    ivec2 q = min(ivec2(frag), pc.acc_size - 1);
    uvec4 rr = reliefs[q.y * pc.acc_size.x + q.x];
    if (rr.y == 0u) return vec3(1.0);
    vec2 nxy = unpackSnorm2x16(rr.x);
    vec3 N = vec3(nxy, sqrt(max(0.0, 1.0 - dot(nxy, nxy))));
    float es = unpackHalf2x16(rr.y).x;
    bool gl = es < 0.0;
    float e = abs(es);
    vec3 gain = vec3(unpackHalf2x16(rr.z), unpackHalf2x16(rr.w).x);
    vec3 L3 = normalize(vec3(-d * 0.894427, 0.447214));
    vec3 H3 = normalize(L3 + vec3(0.0, 0.0, 1.0));
    float spec = pow(max(dot(N, H3), 0.0), e) * (e + 2.0) * 0.125;
    if (gl) {
        float rim = 1.0 - N.z;
        float facing = dot(N.xy, L3.xy) / max(length(N.xy) * length(L3.xy), 1e-6);
        return gain * (0.10 + 3.0 * rim * (0.5 + 0.5 * facing) + 0.6 * spec);
    }
    float diff = max(dot(N, L3), 0.0);
    return gain * (0.5 * diff + spec);
}

vec3 haze(vec2 P) {
    vec2 a0 = r0.xy, b0 = r0.zw, a1 = r1.xy, b1 = r1.zw;
    vec2 da = a1 - a0, db = b1 - b0, e0 = b0 - a0, de = db - da;
    vec2 m0 = 0.5 * (a0 + b0), md = 0.5 * (da + db);
    float L2 = dot(md, md);
    if (L2 < 1e-12) return vec3(0.0);
    float s = dot(P - m0, md) / L2;
    vec2 es = e0 + s * de;
    float x0, w, t;
    vec2 rd;
    if (dot(es, es) < 0.25) {
        // Thinner than half a pixel here: a filtered line along the middle ray.
        rd = md * inversesqrt(L2);
        w = abs(cross2(es, rd));
        float xc = cross2(rd, P - (m0 + s * md));
        if (cross2(rd, es) < 0.0) xc = -xc;  // measure towards B
        x0 = -(xc + 0.5 * w);  // band [x0, x0 + w] relative to the pixel
        t = 0.5;
    } else {
        // Invert P = A(s) + t e(s): cross(P - A(s), e(s)) = 0, quadratic in s.
        vec2 q = P - a0;
        float A2 = -cross2(da, de);
        float B1 = cross2(q, de) - cross2(da, e0);
        float C0 = cross2(q, e0);
        float sl = s;
        if (abs(A2) <= 1e-7 * (abs(B1) + abs(C0))) {
            if (abs(B1) > 1e-20) sl = -C0 / B1;
        } else {
            float disc = B1 * B1 - 4.0 * A2 * C0;
            if (disc >= 0.0) {
                float sq = sqrt(disc);
                float qq = -0.5 * (B1 + (B1 >= 0.0 ? sq : -sq));
                float r1_ = qq / A2, r2_ = abs(qq) > 1e-30 ? C0 / qq : r1_;
                sl = abs(r1_ - s) < abs(r2_ - s) ? r1_ : r2_;
            }
        }
        s = sl;
        es = e0 + s * de;
        float ee = dot(es, es);
        if (ee < 1e-12) return vec3(0.0);
        t = dot(P - (a0 + s * da), es) / ee;
        rd = mix(da, db, t);
        float rl = length(rd);
        if (rl < 1e-12) return vec3(0.0);
        rd /= rl;
        w = abs(cross2(es, rd));
        x0 = -t * w;
    }
    if (s < 0.0 || s > 1.0) return vec3(0.0);
    float dens = band_density(x0, w);
    if (dens <= 0.0) return vec3(0.0);
    vec3 wt = mix(r2.rgb, r3.rgb, clamp(t, 0.0, 1.0));
    vec3 v = wt * dens;
    return v * relief(P, vec2(rd.x, -rd.y));
}

vec3 bevel(vec2 P) {
    vec2 pa = r0.xy, pb = r0.zw;
    vec2 nf = r1.xy, dw = r1.zw;  // world
    vec2 inw = vec2(-nf.x, nf.y);
    uint meta = floatBitsToUint(r3.w);
    int shape = int(meta >> 2), kind = int(meta & 3u);
    Shape sh = shapes[shape];
    float depth = min(sh.geo.x, 0.1);
    float steps = depth * pc.ka >= 1.0 ? min(ceil(depth * pc.ka), 64.0) : 2.0;
    float spx = dot(P - pa, inw);
    if (spx < 0.0 || spx >= steps) return vec3(0.0);
    vec4 mk = mask_at(P);
    if (int(mk.x) != shape || mk.y < 0.0) return vec3(0.0);
    vec2 e = pb - pa;
    float l = length(e);
    vec2 ax = l > 1e-6 ? e / l : vec2(-inw.y, inw.x);
    float along = dot(P - pa, ax);
    float dens = band_density(-along, l);
    if (dens <= 0.0) return vec3(0.0);
    float f = l > 1e-6 ? clamp(along / l, 0.0, 1.0) : 0.5;
    vec3 dep = mix(r2.rgb, r3.rgb, f) * dens;
    return bevel_response(sh.meta.y, kind, dep, nf, dw, spx / pc.ka, sh.geo.x, sh.geo.y) * pc.surface_gain;
}

void main() {
    vec2 P = gl_FragCoord.xy;
    vec3 v = r2.w < 0.5 ? haze(P) : bevel(P);
    if (!(v.x + v.y + v.z > 0.0) || any(isnan(v)) || any(isinf(v))) discard;
    outLight = vec4(v, 0.0);
}
