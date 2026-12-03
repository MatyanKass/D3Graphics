// d3graphics2d: 2D light transport ("2D, but looks 3D").
//
// Units: metres, seconds, radians, nanometres for wavelengths. World: X right, Y up.
// This header is the CPU reference: optics formulas, the 2D scene (polygons, circles,
// thin mirrors) with a BVH, path tracing from the lights, and a float image renderer.
// The GPU renderer (renderer2d.h) runs the same algorithm and must match it.
#pragma once

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "d3/core/math.h"

namespace d3::g2d {

using d3::vec3;

struct vec2 {
    float x = 0, y = 0;
    vec2() = default;
    constexpr vec2(float a, float b) : x(a), y(b) {}
};
inline vec2 operator+(vec2 a, vec2 b) { return {a.x + b.x, a.y + b.y}; }
inline vec2 operator-(vec2 a, vec2 b) { return {a.x - b.x, a.y - b.y}; }
inline vec2 operator-(vec2 a) { return {-a.x, -a.y}; }
inline vec2 operator*(vec2 a, float s) { return {a.x * s, a.y * s}; }
inline vec2 operator*(float s, vec2 a) { return {a.x * s, a.y * s}; }
inline vec2 operator/(vec2 a, float s) { return {a.x / s, a.y / s}; }
inline float dot(vec2 a, vec2 b) { return a.x * b.x + a.y * b.y; }
inline float cross(vec2 a, vec2 b) { return a.x * b.y - a.y * b.x; }
inline float length(vec2 a) { return std::sqrt(dot(a, a)); }
inline vec2 normalize(vec2 a) {
    float l = length(a);
    return l > 0 ? a / l : vec2(1, 0);
}
inline vec2 perp(vec2 a) { return {-a.y, a.x}; }  // +90 degrees
inline vec2 reflect(vec2 d, vec2 n) { return d - n * (2.0f * dot(d, n)); }

// ---- Optics -------------------------------------------------------------------------

// A ray: origin, unit direction, wavelength (0 = not spectral: uses ior_d) and power.
struct Ray2 {
    vec2 o, d;
    float lambda_nm = 0;
    float power = 1;
};

enum class Surf : uint32_t { Diffuse = 0, Mirror = 1, Glass = 2, Emissive = 3, Absorber = 4 };

struct Material2 {
    Surf kind = Surf::Diffuse;
    vec3 albedo{0.8f, 0.8f, 0.8f};  // diffuse/metal colour; glass: transmission tint per crossing
    float ior_d = 1.5f;             // refractive index at 587.6 nm (glass)
    float abbe = 60.0f;             // Abbe number (smaller = more dispersion; <= 0: none)
    float roughness = 0.0f;         // mirror/metal: 0 = perfect
    vec3 emission{0, 0, 0};         // emissive fill colour (visual only, lights are Light2)
};

constexpr float kLambdaD = 587.6f, kLambdaF = 486.1f, kLambdaC = 656.3f;
constexpr float kLambdaMin = 380.0f, kLambdaMax = 780.0f;

// Cauchy n(l) = A + B / l^2 fitted to ior_d and the Abbe number. lambda <= 0 -> ior_d.
float ior_at(const Material2& m, float lambda_nm);
// Unpolarised Fresnel reflectance; 1 on total internal reflection.
float fresnel_dielectric(float cos_i, float n1, float n2);
// Refract unit d through a surface with unit normal n facing against d, eta = n1/n2.
// Returns false on total internal reflection (out untouched).
bool refract2(vec2 d, vec2 n, float eta, vec2& out);
// CIE 1931 (Wyman-Sloan-Shirley multi-lobe fit) -> linear sRGB. Out-of-gamut spectral
// colours are desaturated towards their own luminance until no channel is negative (keeps
// yellow and cyan in a rainbow instead of hard R/G/B bands from clamping), and
// scaled so that the average over 380..780 nm (uniform) is exactly (1, 1, 1).
vec3 wavelength_to_linear_srgb(float lambda_nm);
// Same before the white normalisation (what the GPU computes; it gets the scale per light).
vec3 wavelength_to_linear_srgb_raw(float lambda_nm);
vec3 spectral_white_norm();  // average of the raw curve over 380..780 nm
// Blackbody spectrum at T relative to the D65-ish 6504 K one (1 everywhere at 6504 K).
float planck_relative(float lambda_nm, float temperature_k);

// ---- Scene ----------------------------------------------------------------------------

// One closed contour. Counter-clockwise = solid, clockwise = hole (material on the left
// of each edge a->b).
struct Polygon2 {
    std::vector<vec2> pts;
};
float signed_area(const Polygon2& p);  // > 0 for counter-clockwise

struct Light2 {
    enum Kind : uint32_t { Point = 0, Beam = 1, Spot = 2 };
    Kind kind = Point;
    vec2 pos{0, 0};
    vec2 dir{1, 0};            // Beam/Spot: main direction (normalised on upload)
    float width = 0.0f;        // Beam: width of the parallel beam; Spot: size of the emitter
    float spread = 0.0f;       // Spot: half angle; Beam: divergence half angle (radians)
    float power = 1.0f;        // relative power (rays are distributed by power)
    float temperature_k = 6504.0f;
    bool spectral = true;      // true: one wavelength per ray (dispersion); false: RGB ray
    vec3 tint{1, 1, 1};
    float softness = 0.0f;     // Beam/Spot emitter: 0 = flat profile with hard edges, 1 = triangular (soft edges)
};

// Beam profile: maps a stratified u in [0,1) to an offset in [-0.5, 0.5] (inverse CDF of a
// mix of the flat and the triangular profile). Shared with the GPU.
float beam_offset(float u, float softness);

// Primitive in the BVH. kind: 0 = solid edge (a->b, outward normal on the right),
// 1 = circle (a = centre, b.x = radius), 2 = thin two-sided segment (mirror strip).
struct Prim2 {
    vec2 a, b;
    uint32_t kind = 0;
    int32_t shape = 0;
};

struct Shape2 {
    enum Kind : uint32_t { Polygon = 0, Circle = 1, Segment = 2 };
    Kind kind = Polygon;
    int32_t material = 0;
    float bevel = 0;   // "looks 3D": width of the rounded bevel (m); 0 = flat
    float height = 0;  // bevel height (m): steepness of the bevel profile
    // > 0: a raised relief (logo letters) that light passes over instead of hitting: rays
    // cross it unchanged and light its face and bevel (seen from above) with this gain
    // instead of the haze. 0: a solid shape.
    float relief = 0;
    uint32_t first_prim = 0, prim_count = 0;  // into Scene2::prims (original order)
    vec2 bmin, bmax;
};

struct BvhNode2 {
    vec2 bmin, bmax;
    int32_t left_or_first = 0;  // internal: index of the left child (right = +1); leaf: first index
    int32_t count = 0;          // > 0: leaf with `count` entries of Scene2::prim_index
};

struct Hit2 {
    float t = 0;
    vec2 n;             // geometric outward normal (two-sided segments: facing the ray)
    int material = -1;
    bool inside = false;  // the ray hit the surface from inside the shape
    int shape = -1;
    int prim = -1;
};

// Limits for scenes and settings, which may come from untrusted project files: anything
// outside them (or not finite) is refused with a message instead of hanging the GPU, reading
// out of bounds or exhausting memory.
struct Limits2 {
    static constexpr int kMaxLights = 64;
    static constexpr int kMaxMaterials = 4096;
    static constexpr int kMaxShapes = 16383;          // packed in 16 bits on the GPU
    static constexpr int kMaxContours = 1024;         // per polygon
    static constexpr int kMaxContourPoints = 65536;   // per contour
    static constexpr int kMaxPrims = 262144;          // edges + circles + segments, whole scene
    static constexpr float kMaxCoord = 1.0e5f;        // |coordinates| and sizes (m)
    static constexpr float kMaxGain = 1.0e4f;         // relief face gain, albedo, emission, tint
    static constexpr int kMaxImageSize = 8192;        // width, height (<= 0 is clamped to 1)
    static constexpr int kMaxRaysPerFrame = 1 << 26;  // ray method
    static constexpr int kMaxBounces = 64;
};

class Scene2;
// true when every value is finite and within Limits2 (and indices are valid); otherwise
// false with a message naming the first problem.
bool validate_scene(const Scene2& s, std::string* error = nullptr);

class Scene2 {
public:
    // The builders refuse invalid input (not finite, out of Limits2, unknown material):
    // nothing is added, the id is -1 (add_light: false) and `error` says why.
    int add_material(const Material2& m);
    // Contours with mixed orientation (holes clockwise) form one shape.
    int add_polygon(const std::vector<Polygon2>& contours, int material, float bevel = 0, float height = 0);
    int add_circle(vec2 c, float r, int material, float bevel = 0, float height = 0);
    // Thin two-sided strip (flat mirror); `thickness` is only drawn, rays see a line.
    int add_segment(vec2 a, vec2 b, int material, float thickness = 0.02f);
    bool add_light(const Light2& l);
    // Makes a polygon/circle a relief (see Shape2::relief); face_gain > 0.
    void set_relief(int shape, float face_gain);
    void clear();
    // Builds the BVH; call after adding geometry (intersect() calls it lazily too).
    void build();
    // After primitives moved (same count and order as at build()): recomputes the boxes of
    // the existing tree bottom-up instead of building a new one. false when there is no tree
    // for these primitives (nothing changed).
    bool refit();

    bool contains(int shape, vec2 p) const;
    // Glass materials whose shapes contain p, outermost (largest) first: the medium stack.
    std::vector<int> media_at(vec2 p) const;

    std::vector<Material2> materials;
    std::vector<Shape2> shapes;
    std::vector<Prim2> prims;
    std::vector<Light2> lights;
    std::vector<BvhNode2> nodes;
    std::vector<uint32_t> prim_index;
    std::vector<float> shape_thickness;  // per shape (segments)
    bool built = false;
    std::string error;  // why the last refused builder call was refused
};

constexpr float kRayEps = 1e-4f;  // spawn offset (m)

bool intersect(const Scene2& s, const Ray2& r, Hit2& hit, float tmax = 1e30f);

// ---- Transport (shared with the GPU) --------------------------------------------------

struct Camera2 {
    vec2 center{0, 0};
    float height_m = 9.0f;  // visible height; width follows the image aspect
};

enum class Quality { Realtime, Offline };

// How the GPU renderer carries light from the lights into the haze (CPU reference: Rays).
//   Wedge: neighbouring rays of the same topology bound thin beams that are rasterised as
//          a whole (noise free, a few thousand rays per light; default).
//   Rays:  every ray's segments rasterised one by one with atomics (the original method;
//          noisy, slow; kept for comparisons and the CPU-reference tests).
enum class Method { Wedge, Rays };

// Wedge method: what a diffuse surface does with the light that hits it.
//   Glow:  a soft pool of light around the hit: the light the surface scatters into the haze
//          within bounce_radius, splatted into a low-resolution grid and spread by one blur
//          (cost independent of the scene; default). Its energy is that of a Lambertian
//          bounce whose rays travel bounce_radius; it is not occluded.
//   Beams: the bounce fans out into beams that travel on until they hit something (closer to
//          the ray method, but streaks across the view and several ms per frame).
// The ray method (and the CPU reference) always bounce with rays.
enum class Bounce { Glow, Beams };

struct RenderSettings2 {
    int width = 1280, height = 720;
    int rays_per_frame = 1 << 18;
    int max_bounces = 8;
    float haze = 1.0f;          // brightness of light scattered by the air (beams)
    float exposure_ev = 0.0f;
    bool accumulate = false;    // keep adding frames until settings/scene/camera change
    uint32_t seed = 1;          // same seed -> same image (use one seed for a whole clip)
    Quality quality = Quality::Realtime;
    float ambient = 0.03f;      // fill light for shapes (so unlit letters still read)
    float surface_gain = 1.0f;  // brightness of lit surfaces/bevels relative to haze
    float glow = 0.0f;          // soft halo around bright light (blurred light added back); 0 = off
    Method method = Method::Wedge;
    // Wedge method (0 = automatic by quality): layers (wavelengths) of spectral lights,
    // rays per layer before refinement, bisection depth at topology changes.
    int wedge_layers = 0, wedge_samples = 0, wedge_refine = -1;
    Bounce bounce = Bounce::Glow;  // wedge method: what diffuse surfaces do (see Bounce)
    float bounce_radius = 1.2f;    // Bounce::Glow: how far the bounced light reaches (m)
};

// true when the settings and camera are finite and within Limits2 (see validate_scene).
bool validate_settings(const RenderSettings2& rs, const Camera2& cam, std::string* error = nullptr);

// Path of one ray as straight segments with the weight carried along each.
struct PathSeg2 {
    vec2 a, b;
    vec3 weight;
    int bounce = 0;
    int relief = -1;  // relief shape the segment runs over (-1: open air / haze)
};
struct HitEvent2 {
    vec2 p, n_face, d;  // hit point, normal facing the incoming ray, incoming direction
    vec3 weight;        // weight arriving at the surface
    vec3 deposit;       // what lights the bevel (albedo/fresnel applied by kind)
    int shape = -1;
    Surf kind = Surf::Diffuse;
    bool specular = false;
};

// Integer hashing / low-discrepancy numbers, bit-identical on CPU and GPU.
uint32_t hash_u32(uint32_t x);
uint32_t hash3(uint32_t a, uint32_t b, uint32_t c);
float u01(uint32_t h);  // top 24 bits -> [0, 1)

// Per-light data derived on upload (also what the GPU gets).
struct LightSetup2 {
    uint32_t first_ray = 0, ray_count = 0;
    float weight = 1;    // (P_l / n_l) / (P_total / N)
    vec3 color_spectral; // multiplies raw(lambda) * planck_relative(lambda, T)
    vec3 color_rgb;      // non-spectral ray colour
    int media[4] = {-1, -1, -1, -1};
    int media_count = 0;
};
std::vector<LightSetup2> setup_lights(const Scene2& s, uint32_t total_rays, float& total_power);

// Generates ray `index` (0..total_rays-1) of a frame: origin, direction, wavelength, colour.
Ray2 emit_ray(const Scene2& s, const std::vector<LightSetup2>& ls, uint32_t index, uint32_t seed, vec3& color, int& light);

// Traces one ray through the scene. Segments end at a hit or at tmax.
void trace_path(const Scene2& s, Ray2 ray, vec3 color, const int* media, int media_count, int max_bounces,
                uint32_t seed, uint32_t index, std::vector<PathSeg2>& segs, std::vector<HitEvent2>* hits = nullptr,
                float tfar = 1e3f);

// CPU reference renderer: linear light before resolve (no ambient, no tonemap), RGB float,
// width*height*3, top row first. Same units as Renderer2D::readback_linear. Empty when the
// scene or the settings are invalid (validate_scene / validate_settings).
std::vector<float> render_reference(const Scene2& s, const Camera2& cam, const RenderSettings2& rs);

}  // namespace d3::g2d
