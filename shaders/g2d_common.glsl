// d3graphics2d shared GLSL: data layout, hashing, optics, BVH traversal.
// Mirrors d3graphics2d/src/optics.cpp function by function (the CPU reference).

struct Prim {
    vec4 ab;     // a.xy, b.xy (circle: centre, radius in b.x)
    ivec4 meta;  // kind (0 edge, 1 circle, 2 two-sided segment), shape, 1: edge of an opaque relief
};
struct Node {
    vec4 box;    // bmin.xy, bmax.xy
    ivec4 meta;  // left_or_first, count
};
struct Shape {
    ivec4 meta;  // kind (0 polygon, 1 circle, 2 segment), material, first_prim, prim_count
    vec4 geo;    // bevel, height, thickness, relief face gain (0: solid)
    vec4 box;    // bmin.xy, bmax.xy
};
struct Material {
    vec4 albedo;    // rgb, kind
    vec4 emission;  // rgb, roughness
    vec4 optics;    // ior_d, abbe, cauchy A, cauchy B
};
struct Light {
    vec4 pos_dir;    // pos.xy, dir.xy (unit)
    vec4 params;     // width, spread, temperature K, weight
    vec4 col_spec;   // rgb (multiplies raw(lambda) * planck), kind
    vec4 col_rgb;    // rgb, spectral flag
    uvec4 range;     // first ray, ray count, media count, beam softness (float bits)
    ivec4 media;     // medium stack at the light, outermost first
    uvec4 wedge;     // wedge method: first pair, layers, samples per layer, pairs per layer
};

// Raster stages (g2d_wedge.vert/.frag) define G2D_RASTER: they only read buffers.
#ifdef G2D_RASTER
#define G2D_RW readonly
#else
#define G2D_RW
#endif
layout(std430, set = 0, binding = 0) readonly buffer Prims { Prim prims[]; };
layout(std430, set = 0, binding = 1) readonly buffer Nodes { Node nodes[]; };
layout(std430, set = 0, binding = 2) readonly buffer PrimIndex { uint prim_index[]; };
layout(std430, set = 0, binding = 3) readonly buffer Shapes { Shape shapes[]; };
layout(std430, set = 0, binding = 4) readonly buffer Materials { Material materials[]; };
layout(std430, set = 0, binding = 5) readonly buffer Lights { Light lights[]; };
layout(std430, set = 0, binding = 6) G2D_RW buffer AccumU { uint accU[]; };   // fixed point RGB per accumulation pixel
layout(std430, set = 0, binding = 7) G2D_RW buffer AccumF { vec4 accF[]; };   // float running sum per accumulation pixel
layout(std430, set = 0, binding = 8) G2D_RW buffer Mask { vec4 mask[]; };     // per output pixel: shape, signed depth (m), outward normal
#ifndef G2D_RASTER
layout(set = 0, binding = 9, rgba8) uniform writeonly image2D outImage;
#endif
layout(std430, set = 0, binding = 10) G2D_RW buffer GlowA { vec4 glowA[]; };  // 1/4-res light, blurred in place via B
layout(std430, set = 0, binding = 11) G2D_RW buffer GlowB { vec4 glowB[]; };
// Wedge method: 4 x vec4 per wedge (see g2d_wedge.comp), per-pair counts/offsets, draw args.
layout(std430, set = 0, binding = 12) G2D_RW buffer Wedges { vec4 wedges[]; };
layout(std430, set = 0, binding = 13) G2D_RW buffer PairCounts { uint pair_count[]; };
layout(std430, set = 0, binding = 14) G2D_RW buffer DrawArgs { uint draw_args[]; };  // VkDrawIndirectCommand
layout(set = 0, binding = 15) uniform sampler2D wedgeLight;  // light rasterised by the wedges (fold)
// BVH without the edges of opaque reliefs (the wedge tracer does not need them).
layout(std430, set = 0, binding = 16) readonly buffer WNodes { Node wnodes[]; };
layout(std430, set = 0, binding = 17) readonly buffer WPrimIndex { uint wprim_index[]; };
// Wedge refinement: two interval lists (rounds ping-pong), see g2d_wedge.comp.
layout(std430, set = 0, binding = 18) G2D_RW buffer Intervals { uint intervals[]; };
layout(std430, set = 0, binding = 19) G2D_RW buffer RayTab { uvec2 ray_tab[]; };    // path of each ray in the pool
layout(std430, set = 0, binding = 20) G2D_RW buffer SegPool { uvec4 segpool[]; };   // traced paths
layout(std430, set = 0, binding = 21) G2D_RW buffer RayReq { uvec2 ray_req[]; };    // rays to trace next round
layout(std430, set = 0, binding = 22) G2D_RW buffer Reliefs { uvec4 reliefs[]; };   // per accumulation pixel (g2d_relief.comp)

layout(push_constant) uniform PC {
    vec2 view_lt;     // world x of the left edge, world y of the top edge
    float k;          // output pixels per metre
    float ka;         // accumulation pixels per metre
    ivec2 out_size;
    ivec2 acc_size;
    uint first_ray;
    uint total_rays;  // rays in the whole frame (stratification)
    uint batch_rays;
    uint n_lights;
    uint max_bounces;
    uint seed;
    uint flags;       // 1: Wu (two-tap) rasterisation
    float haze;
    float surface_gain;
    float tfar;
    float fp_scale;
    float resolve_scale;
    float exposure_mul;
    float ambient;
    uint n_shapes;
    uint div;
    float glow;       // strength of the blurred light added back in resolve (0: off)
    uint glow_pass;   // g2d_glow.comp: 0 downsample, 1 horizontal, 2 vertical
    ivec2 glow_size;  // glow grid (output / 4)
    uint n_pairs;     // wedge method: neighbouring ray pairs in the frame
    uint wedge_cap;   // capacity of the wedge buffer (records)
    uint refine;      // max bisection depth where neighbouring rays change topology
    uint wedge_mode;  // g2d_wedge.comp: 0 count, 1 emit
} pc;

const float PI = 3.14159265358979323846;
const float LAMBDA_MIN = 380.0, LAMBDA_MAX = 780.0;
const float RAY_EPS = 1e-4;
const float TMIN = 1e-6, EDGE_SLACK = 1e-5;

uint hash_u32(uint x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}
uint hash3(uint a, uint b, uint c) { return hash_u32(a ^ hash_u32(b ^ hash_u32(c + 0x9e3779b9u))); }
float u01(uint h) { return float(h >> 8) * (1.0 / 16777216.0); }

float cross2(vec2 a, vec2 b) { return a.x * b.y - a.y * b.x; }
vec2 perp2(vec2 a) { return vec2(-a.y, a.x); }
vec2 safe_normalize(vec2 a) {
    float l = length(a);
    return l > 0.0 ? a / l : vec2(1.0, 0.0);
}

float ior_at(int m, float lambda) {
    vec4 o = materials[m].optics;
    if (lambda <= 0.0 || o.y <= 0.0) return o.x;
    float l = lambda * 1e-3;
    return o.z + o.w / (l * l);
}

float fresnel_dielectric(float cos_i, float n1, float n2) {
    cos_i = min(abs(cos_i), 1.0);
    float eta = n1 / n2;
    float sin_t2 = eta * eta * max(0.0, 1.0 - cos_i * cos_i);
    if (sin_t2 >= 1.0) return 1.0;
    float cos_t = sqrt(1.0 - sin_t2);
    float rs = (n1 * cos_i - n2 * cos_t) / (n1 * cos_i + n2 * cos_t);
    float rp = (n1 * cos_t - n2 * cos_i) / (n1 * cos_t + n2 * cos_i);
    float f = 0.5 * (rs * rs + rp * rp);
    return (isnan(f) || isinf(f)) ? 1.0 : min(f, 1.0);
}

bool refract2(vec2 d, vec2 n, float eta, out vec2 o) {
    float cos_i = clamp(-dot(n, d), -1.0, 1.0);
    float k = 1.0 - eta * eta * (1.0 - cos_i * cos_i);
    o = d;
    if (k < 0.0) return false;
    o = safe_normalize(d * eta + n * (eta * cos_i - sqrt(k)));
    return true;
}

float lobe(float x, float mu, float s1, float s2) {
    float t = (x - mu) / (x < mu ? s1 : s2);
    return exp(-0.5 * t * t);
}
vec3 wavelength_rgb_raw(float l) {
    float X = 1.056 * lobe(l, 599.8, 37.9, 31.0) + 0.362 * lobe(l, 442.0, 16.0, 26.7) - 0.065 * lobe(l, 501.1, 20.4, 26.2);
    float Y = 0.821 * lobe(l, 568.8, 46.9, 40.5) + 0.286 * lobe(l, 530.9, 16.3, 31.1);
    float Z = 1.217 * lobe(l, 437.0, 11.8, 36.0) + 0.681 * lobe(l, 459.0, 26.0, 13.8);
    vec3 c = vec3(3.2406 * X - 1.5372 * Y - 0.4986 * Z, -0.9689 * X + 1.8758 * Y + 0.0415 * Z,
                  0.0557 * X - 0.2040 * Y + 1.0570 * Z);
    float m = min(c.x, min(c.y, c.z));  // soft gamut mapping (optics.cpp)
    if (m < 0.0) c -= vec3(m);
    return c;
}
float beam_offset(float u, float softness) {
    float flat_ = u - 0.5;
    float tri = u < 0.5 ? 0.5 * (sqrt(2.0 * u) - 1.0) : 0.5 * (1.0 - sqrt(2.0 * (1.0 - u)));
    return flat_ + (tri - flat_) * clamp(softness, 0.0, 1.0);
}
float planck_relative(float l, float T) {
    T = clamp(T, 1000.0, 40000.0);
    const float c2 = 1.4388e7;
    return (exp(c2 / (l * 6504.0)) - 1.0) / (exp(c2 / (l * T)) - 1.0);
}

// ---- Intersection ---------------------------------------------------------------------

bool box_hit(vec4 b, vec2 o, vec2 inv, float tmax) {
    float tx1 = (b.x - o.x) * inv.x, tx2 = (b.z - o.x) * inv.x;
    float ty1 = (b.y - o.y) * inv.y, ty2 = (b.w - o.y) * inv.y;
    float t0 = max(min(tx1, tx2), min(ty1, ty2));
    float t1 = min(max(tx1, tx2), max(ty1, ty2));
    return b.x <= b.z && b.y <= b.w && t1 >= max(t0, 0.0) && t0 < tmax;  // empty (inverted) boxes never hit
}

float hit_prim(Prim p, vec2 o, vec2 d, out vec2 n) {
    n = vec2(0.0, 1.0);
    if (p.meta.x == 1) {
        vec2 c = p.ab.xy;
        float r = p.ab.z;
        vec2 oc = o - c;
        float b = dot(oc, d), cc = dot(oc, oc) - r * r;
        float disc = b * b - cc;
        if (disc < 0.0) return -1.0;
        float sq = sqrt(disc);
        float t = -b - sq;
        if (t <= TMIN) t = -b + sq;
        if (t <= TMIN) return -1.0;
        n = safe_normalize(o + d * t - c);
        return t;
    }
    vec2 a = p.ab.xy, e = p.ab.zw - p.ab.xy;
    float denom = cross2(d, e);
    float el = length(e);
    if (abs(denom) < 1e-9 * el) return -1.0;
    vec2 ao = a - o;
    float t = cross2(ao, e) / denom;
    float s = cross2(ao, d) / denom;
    if (!(t > TMIN) || s < -EDGE_SLACK || s > 1.0 + EDGE_SLACK) return -1.0;
    n = vec2(e.y, -e.x) / el;
    return t;
}

struct Hit {
    float t;
    vec2 n;
    int material;
    int shape;
    int prim;
    bool inside;
};

bool intersect(vec2 o, vec2 d, float tmax, out Hit h) {
    h.t = tmax;
    h.n = vec2(0.0, 1.0);
    h.material = -1;
    h.shape = -1;
    h.prim = -1;
    h.inside = false;
    vec2 inv = vec2(d.x != 0.0 ? 1.0 / d.x : 1e30, d.y != 0.0 ? 1.0 / d.y : 1e30);
    float best = tmax;
    int best_prim = -1;
    vec2 best_n = vec2(0.0, 1.0);
    int stack[32];
    int sp = 0;
    stack[sp++] = 0;
    while (sp > 0) {
        Node nd = nodes[stack[--sp]];
        if (!box_hit(nd.box, o, inv, best)) continue;
        if (nd.meta.y > 0) {
            for (int i = nd.meta.x; i < nd.meta.x + nd.meta.y; ++i) {
                int pi = int(prim_index[i]);
                vec2 n;
                float t = hit_prim(prims[pi], o, d, n);
                if (t > 0.0 && t < best) {
                    best = t;
                    best_prim = pi;
                    best_n = n;
                }
            }
        } else if (sp < 30) {
            stack[sp++] = nd.meta.x;
            stack[sp++] = nd.meta.x + 1;
        }
    }
    if (best_prim < 0) return false;
    Prim p = prims[best_prim];
    h.t = best;
    h.prim = best_prim;
    h.shape = p.meta.y;
    h.material = shapes[p.meta.y].meta.y;
    if (p.meta.x == 2) {
        if (dot(best_n, d) > 0.0) best_n = -best_n;
        h.inside = false;
    } else {
        h.inside = dot(best_n, d) > 0.0;
    }
    h.n = best_n;
    return true;
}

// Bevel shading (optics.cpp: bevel_response). kind: 0 diffuse, 1 mirror, 2 glass.
vec3 bevel_response(int m, int kind, vec3 deposit, vec2 nf, vec2 d, float s, float bevel, float height) {
    float nx = nf.x, ny = nf.y, nz = 0.0;
    if (bevel > 0.0) {
        float u = clamp(s / bevel, 0.0, 1.0);
        float q = 1.0 - u;
        float slope = (height / bevel) * q / sqrt(max(1.0 - q * q, 1e-4));
        float inv = 1.0 / sqrt(slope * slope + 1.0);
        nx = nf.x * slope * inv;
        ny = nf.y * slope * inv;
        nz = inv;
    }
    float lx = -d.x, ly = -d.y;
    float diff = max(0.0, nx * lx + ny * ly);
    float hl = 1.0 / sqrt(lx * lx + ly * ly + 1.0);
    float ndh = max(0.0, (nx * lx + ny * ly + nz) * hl);
    float r = materials[m].emission.w;
    float e = min(256.0, 2.0 / (r * r + 0.004));
    float spec = pow(ndh, e) * (e + 2.0) * 0.125;
    if (kind == 0) return deposit * diff;
    if (kind == 1) return deposit * (0.2 * diff + spec);
    return deposit * spec;
}

// 3D normal of the bevel at inward depth s (m) for outward 2D normal n.
vec3 bevel_normal(vec2 n, float s, float bevel, float height) {
    if (bevel <= 0.0 || s >= bevel) return vec3(0.0, 0.0, 1.0);
    float u = clamp(s / bevel, 0.0, 1.0);
    float q = 1.0 - u;
    float slope = (height / bevel) * q / sqrt(max(1.0 - q * q, 1e-4));
    return normalize(vec3(n * slope, 1.0));
}
