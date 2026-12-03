// CPU reference of the d3graphics2d light transport. The GLSL in shaders/g2d_*.comp
// mirrors this file function by function; keep them in step.
#include "d3/g2d/optics.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numeric>
#include <string>

namespace d3::g2d {

// ---- Optics -------------------------------------------------------------------------

float ior_at(const Material2& m, float lambda_nm) {
    if (lambda_nm <= 0.0f || m.abbe <= 0.0f) return m.ior_d;
    // Cauchy with wavelengths in micrometres.
    const float ld = kLambdaD * 1e-3f, lf = kLambdaF * 1e-3f, lc = kLambdaC * 1e-3f;
    float B = (m.ior_d - 1.0f) / (m.abbe * (1.0f / (lf * lf) - 1.0f / (lc * lc)));
    float A = m.ior_d - B / (ld * ld);
    float l = lambda_nm * 1e-3f;
    return A + B / (l * l);
}

float fresnel_dielectric(float cos_i, float n1, float n2) {
    cos_i = std::fmin(std::fabs(cos_i), 1.0f);
    float eta = n1 / n2;
    float sin_t2 = eta * eta * std::fmax(0.0f, 1.0f - cos_i * cos_i);
    if (sin_t2 >= 1.0f) return 1.0f;
    float cos_t = std::sqrt(1.0f - sin_t2);
    float rs = (n1 * cos_i - n2 * cos_t) / (n1 * cos_i + n2 * cos_t);
    float rp = (n1 * cos_t - n2 * cos_i) / (n1 * cos_t + n2 * cos_i);
    float f = 0.5f * (rs * rs + rp * rp);
    return std::isfinite(f) ? std::fmin(f, 1.0f) : 1.0f;
}

bool refract2(vec2 d, vec2 n, float eta, vec2& out) {
    float cos_i = std::fmin(1.0f, std::fmax(-1.0f, -dot(n, d)));
    float k = 1.0f - eta * eta * (1.0f - cos_i * cos_i);
    if (k < 0.0f) return false;
    out = normalize(d * eta + n * (eta * cos_i - std::sqrt(k)));
    return true;
}

static float lobe(float x, float mu, float s1, float s2) {
    float t = (x - mu) / (x < mu ? s1 : s2);
    return std::exp(-0.5f * t * t);
}

vec3 wavelength_to_linear_srgb_raw(float l) {
    float X = 1.056f * lobe(l, 599.8f, 37.9f, 31.0f) + 0.362f * lobe(l, 442.0f, 16.0f, 26.7f) -
              0.065f * lobe(l, 501.1f, 20.4f, 26.2f);
    float Y = 0.821f * lobe(l, 568.8f, 46.9f, 40.5f) + 0.286f * lobe(l, 530.9f, 16.3f, 31.1f);
    float Z = 1.217f * lobe(l, 437.0f, 11.8f, 36.0f) + 0.681f * lobe(l, 459.0f, 26.0f, 13.8f);
    vec3 c(3.2406f * X - 1.5372f * Y - 0.4986f * Z, -0.9689f * X + 1.8758f * Y + 0.0415f * Z,
           0.0557f * X - 0.2040f * Y + 1.0570f * Z);
    // Soft gamut mapping: lift out-of-gamut colours by white until the most negative channel
    // is zero (clamping instead turns a rainbow into three flat R/G/B bands).
    float m = std::fmin(c.x, std::fmin(c.y, c.z));
    if (m < 0.0f) c = c - vec3(m, m, m);
    return c;
}

float beam_offset(float u, float softness) {
    float flat = u - 0.5f;
    float tri = u < 0.5f ? 0.5f * (std::sqrt(2.0f * u) - 1.0f) : 0.5f * (1.0f - std::sqrt(2.0f * (1.0f - u)));
    float s = std::fmin(std::fmax(softness, 0.0f), 1.0f);
    return flat + (tri - flat) * s;
}

vec3 spectral_white_norm() {
    static const vec3 norm = [] {
        const int n = 4000;
        double s[3] = {0, 0, 0};
        for (int i = 0; i < n; ++i) {
            vec3 c = wavelength_to_linear_srgb_raw(kLambdaMin + (kLambdaMax - kLambdaMin) * (i + 0.5f) / n);
            s[0] += c.x, s[1] += c.y, s[2] += c.z;
        }
        return vec3(float(s[0] / n), float(s[1] / n), float(s[2] / n));
    }();
    return norm;
}

vec3 wavelength_to_linear_srgb(float l) { return wavelength_to_linear_srgb_raw(l) / spectral_white_norm(); }

float planck_relative(float l, float T) {
    T = std::fmin(std::fmax(T, 1000.0f), 40000.0f);
    const float c2 = 1.4388e7f;  // nm K
    return (std::exp(c2 / (l * 6504.0f)) - 1.0f) / (std::exp(c2 / (l * T)) - 1.0f);
}

float signed_area(const Polygon2& p) {
    double a = 0;
    size_t n = p.pts.size();
    for (size_t i = 0; i < n; ++i) {
        vec2 u = p.pts[i], v = p.pts[(i + 1) % n];
        a += double(u.x) * v.y - double(v.x) * u.y;
    }
    return float(0.5 * a);
}

// ---- Validation -----------------------------------------------------------------------

namespace {
bool fin(float v) { return std::isfinite(v); }
bool fin(vec2 v) { return std::isfinite(v.x) && std::isfinite(v.y); }
bool fin3(vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
bool coord_ok(vec2 v) { return fin(v) && std::fabs(v.x) <= Limits2::kMaxCoord && std::fabs(v.y) <= Limits2::kMaxCoord; }
bool size_ok(float v) { return fin(v) && v >= 0 && v <= Limits2::kMaxCoord; }
bool gain_ok(vec3 v) {
    return fin3(v) && v.x >= 0 && v.y >= 0 && v.z >= 0 && v.x <= Limits2::kMaxGain && v.y <= Limits2::kMaxGain &&
           v.z <= Limits2::kMaxGain;
}
bool fail(std::string* error, const std::string& msg) {
    if (error) *error = msg;
    return false;
}

bool material_ok(const Material2& m, std::string* error) {
    if (uint32_t(m.kind) > uint32_t(Surf::Absorber)) return fail(error, "material: unknown kind");
    if (!gain_ok(m.albedo)) return fail(error, "material: albedo not finite or out of range");
    if (!gain_ok(m.emission)) return fail(error, "material: emission not finite or out of range");
    if (!fin(m.ior_d) || m.ior_d < 1.0f || m.ior_d > 4.0f) return fail(error, "material: ior_d not in [1, 4]");
    if (!fin(m.abbe) || m.abbe > 1000.0f) return fail(error, "material: abbe not finite or above 1000");
    if (!fin(m.roughness) || m.roughness < 0 || m.roughness > 1) return fail(error, "material: roughness not in [0, 1]");
    return true;
}

bool light_ok(const Light2& l, std::string* error) {
    if (uint32_t(l.kind) > uint32_t(Light2::Spot)) return fail(error, "light: unknown kind");
    if (!coord_ok(l.pos)) return fail(error, "light: position not finite or out of range");
    if (!fin(l.dir) || length(l.dir) < 1e-12f || length(l.dir) > Limits2::kMaxCoord)
        return fail(error, "light: direction not finite or zero");
    if (!size_ok(l.width)) return fail(error, "light: width not finite or out of range");
    if (!fin(l.spread) || l.spread < 0 || l.spread > 3.1416f) return fail(error, "light: spread not in [0, pi]");
    if (!fin(l.power) || l.power < 0 || l.power > 1e9f) return fail(error, "light: power not finite or negative");
    if (!fin(l.temperature_k) || l.temperature_k < 0 || l.temperature_k > 1e6f)
        return fail(error, "light: temperature not finite or out of range");
    if (!gain_ok(l.tint)) return fail(error, "light: tint not finite or out of range");
    if (!fin(l.softness) || l.softness < 0 || l.softness > 1) return fail(error, "light: softness not in [0, 1]");
    return true;
}

bool shape_params_ok(int material, size_t materials, float bevel, float height, std::string* error) {
    if (material < 0 || size_t(material) >= materials) return fail(error, "shape: unknown material");
    if (!size_ok(bevel) || !size_ok(height)) return fail(error, "shape: bevel / height not finite or out of range");
    return true;
}
}  // namespace

bool validate_scene(const Scene2& s, std::string* error) {
    if (s.lights.size() > size_t(Limits2::kMaxLights)) return fail(error, "scene: too many lights");
    if (s.materials.size() > size_t(Limits2::kMaxMaterials)) return fail(error, "scene: too many materials");
    if (s.shapes.size() > size_t(Limits2::kMaxShapes)) return fail(error, "scene: too many shapes");
    if (s.prims.size() > size_t(Limits2::kMaxPrims)) return fail(error, "scene: too many edges");
    if (s.shape_thickness.size() != s.shapes.size()) return fail(error, "scene: inconsistent shape data");
    for (const Material2& m : s.materials)
        if (!material_ok(m, error)) return false;
    for (const Light2& l : s.lights)
        if (!light_ok(l, error)) return false;
    for (size_t i = 0; i < s.shapes.size(); ++i) {
        const Shape2& sh = s.shapes[i];
        if (!shape_params_ok(sh.material, s.materials.size(), sh.bevel, sh.height, error)) return false;
        if (!fin(sh.relief) || sh.relief < 0 || sh.relief > Limits2::kMaxGain) return fail(error, "shape: relief gain out of range");
        if (!size_ok(s.shape_thickness[i])) return fail(error, "shape: thickness not finite or out of range");
        if (uint64_t(sh.first_prim) + sh.prim_count > s.prims.size()) return fail(error, "shape: edges out of range");
        if (!fin(sh.bmin) || !fin(sh.bmax)) return fail(error, "shape: bounds not finite");
    }
    for (const Prim2& p : s.prims) {
        if (p.kind > 2 || p.shape < 0 || size_t(p.shape) >= s.shapes.size()) return fail(error, "edge: bad kind or shape");
        if (!coord_ok(p.a)) return fail(error, "edge: point not finite or out of range");
        if (p.kind == 1 ? !(fin(p.b.x) && p.b.x > 0 && p.b.x <= Limits2::kMaxCoord) : !coord_ok(p.b))
            return fail(error, p.kind == 1 ? "circle: radius not finite, not positive or out of range"
                                           : "edge: point not finite or out of range");
    }
    return true;
}

bool validate_settings(const RenderSettings2& rs, const Camera2& cam, std::string* error) {
    if (rs.width > Limits2::kMaxImageSize || rs.height > Limits2::kMaxImageSize)
        return fail(error, "settings: width / height above " + std::to_string(Limits2::kMaxImageSize));
    if (rs.rays_per_frame > Limits2::kMaxRaysPerFrame) return fail(error, "settings: rays_per_frame too large");
    if (rs.max_bounces > Limits2::kMaxBounces) return fail(error, "settings: max_bounces above 64");
    if (rs.wedge_layers > 4096 || rs.wedge_samples > 65536 || rs.wedge_refine > 16)
        return fail(error, "settings: wedge sampling out of range");
    if (uint32_t(rs.quality) > uint32_t(Quality::Offline) || uint32_t(rs.method) > uint32_t(Method::Rays) ||
        uint32_t(rs.bounce) > uint32_t(Bounce::Beams))
        return fail(error, "settings: unknown quality / method / bounce");
    if (!fin(rs.bounce_radius) || rs.bounce_radius < 0 || rs.bounce_radius > Limits2::kMaxCoord)
        return fail(error, "settings: bounce_radius not finite or out of range");
    for (float v : {rs.haze, rs.exposure_ev, rs.ambient, rs.surface_gain, rs.glow})
        if (!fin(v)) return fail(error, "settings: haze / exposure / ambient / surface_gain / glow not finite");
    if (rs.haze < 0 || rs.haze > Limits2::kMaxGain || std::fabs(rs.exposure_ev) > 64 || rs.ambient < 0 ||
        rs.ambient > Limits2::kMaxGain || rs.surface_gain < 0 || rs.surface_gain > Limits2::kMaxGain || rs.glow < 0 ||
        rs.glow > Limits2::kMaxGain)
        return fail(error, "settings: haze / exposure / ambient / surface_gain / glow out of range");
    if (!coord_ok(cam.center)) return fail(error, "camera: centre not finite or out of range");
    if (!fin(cam.height_m) || cam.height_m <= 1e-6f || cam.height_m > Limits2::kMaxCoord)
        return fail(error, "camera: height not finite or out of range");
    return true;
}

// ---- Scene ----------------------------------------------------------------------------

int Scene2::add_material(const Material2& m) {
    if (materials.size() >= size_t(Limits2::kMaxMaterials)) return fail(&error, "scene: too many materials"), -1;
    if (!material_ok(m, &error)) return -1;
    materials.push_back(m);
    return int(materials.size()) - 1;
}

static void grow(vec2& mn, vec2& mx, vec2 p) {
    mn = vec2(std::fmin(mn.x, p.x), std::fmin(mn.y, p.y));
    mx = vec2(std::fmax(mx.x, p.x), std::fmax(mx.y, p.y));
}

int Scene2::add_polygon(const std::vector<Polygon2>& contours, int material, float bevel, float height) {
    if (shapes.size() >= size_t(Limits2::kMaxShapes)) return fail(&error, "scene: too many shapes"), -1;
    if (!shape_params_ok(material, materials.size(), bevel, height, &error)) return -1;
    if (contours.size() > size_t(Limits2::kMaxContours)) return fail(&error, "polygon: too many contours"), -1;
    size_t edges = 0;
    for (const auto& c : contours) {
        if (c.pts.size() > size_t(Limits2::kMaxContourPoints)) return fail(&error, "polygon: contour has too many points"), -1;
        for (vec2 p : c.pts)
            if (!coord_ok(p)) return fail(&error, "polygon: point not finite or out of range"), -1;
        edges += c.pts.size();
    }
    if (prims.size() + edges > size_t(Limits2::kMaxPrims)) return fail(&error, "scene: too many edges"), -1;
    Shape2 sh;
    sh.kind = Shape2::Polygon;
    sh.material = material;
    sh.bevel = bevel;
    sh.height = height > 0 ? height : bevel;
    sh.first_prim = uint32_t(prims.size());
    sh.bmin = vec2(1e30f, 1e30f);
    sh.bmax = vec2(-1e30f, -1e30f);
    int32_t id = int32_t(shapes.size());
    for (const auto& c : contours) {
        size_t n = c.pts.size();
        if (n < 3) continue;
        for (size_t i = 0; i < n; ++i) {
            vec2 a = c.pts[i], b = c.pts[(i + 1) % n];
            if (length(b - a) < 1e-7f) continue;
            Prim2 p;
            p.a = a;
            p.b = b;
            p.kind = 0;
            p.shape = id;
            prims.push_back(p);
            grow(sh.bmin, sh.bmax, a);
        }
    }
    sh.prim_count = uint32_t(prims.size()) - sh.first_prim;
    shapes.push_back(sh);
    shape_thickness.push_back(0);
    built = false;
    return id;
}

int Scene2::add_circle(vec2 c, float r, int material, float bevel, float height) {
    if (shapes.size() >= size_t(Limits2::kMaxShapes)) return fail(&error, "scene: too many shapes"), -1;
    if (prims.size() >= size_t(Limits2::kMaxPrims)) return fail(&error, "scene: too many edges"), -1;
    if (!shape_params_ok(material, materials.size(), bevel, height, &error)) return -1;
    if (!coord_ok(c)) return fail(&error, "circle: centre not finite or out of range"), -1;
    if (!fin(r) || r <= 0 || r > Limits2::kMaxCoord) return fail(&error, "circle: radius not finite, not positive or out of range"), -1;
    Shape2 sh;
    sh.kind = Shape2::Circle;
    sh.material = material;
    sh.bevel = bevel;
    sh.height = height > 0 ? height : bevel;
    sh.first_prim = uint32_t(prims.size());
    sh.prim_count = 1;
    sh.bmin = c - vec2(r, r);
    sh.bmax = c + vec2(r, r);
    Prim2 p;
    p.a = c;
    p.b = vec2(r, 0);
    p.kind = 1;
    p.shape = int32_t(shapes.size());
    prims.push_back(p);
    shapes.push_back(sh);
    shape_thickness.push_back(0);
    built = false;
    return p.shape;
}

int Scene2::add_segment(vec2 a, vec2 b, int material, float thickness) {
    if (shapes.size() >= size_t(Limits2::kMaxShapes)) return fail(&error, "scene: too many shapes"), -1;
    if (prims.size() >= size_t(Limits2::kMaxPrims)) return fail(&error, "scene: too many edges"), -1;
    if (!shape_params_ok(material, materials.size(), 0, 0, &error)) return -1;
    if (!coord_ok(a) || !coord_ok(b)) return fail(&error, "segment: end not finite or out of range"), -1;
    if (!size_ok(thickness)) return fail(&error, "segment: thickness not finite or out of range"), -1;
    Shape2 sh;
    sh.kind = Shape2::Segment;
    sh.material = material;
    sh.bevel = thickness;  // drawn half-width on each side = thickness / 2
    sh.height = 0;
    sh.first_prim = uint32_t(prims.size());
    sh.prim_count = 1;
    sh.bmin = a;
    sh.bmax = a;
    grow(sh.bmin, sh.bmax, b);
    Prim2 p;
    p.a = a;
    p.b = b;
    p.kind = 2;
    p.shape = int32_t(shapes.size());
    prims.push_back(p);
    shapes.push_back(sh);
    shape_thickness.push_back(thickness);
    built = false;
    return p.shape;
}

bool Scene2::add_light(const Light2& l) {
    if (lights.size() >= size_t(Limits2::kMaxLights)) return fail(&error, "scene: too many lights");
    if (!light_ok(l, &error)) return false;
    lights.push_back(l);
    return true;
}

void Scene2::set_relief(int shape, float face_gain) {
    if (shape < 0 || shape >= int(shapes.size()) || shapes[shape].kind == Shape2::Segment) return;
    if (!fin(face_gain) || face_gain > Limits2::kMaxGain) {
        fail(&error, "relief: face gain not finite or out of range");
        return;
    }
    shapes[shape].relief = std::fmax(face_gain, 0.0f);
}

void Scene2::clear() { *this = Scene2{}; }

static void prim_bounds(const Prim2& p, vec2& mn, vec2& mx) {
    if (p.kind == 1) {
        mn = p.a - vec2(p.b.x, p.b.x);
        mx = p.a + vec2(p.b.x, p.b.x);
    } else {
        mn = p.a;
        mx = p.a;
        grow(mn, mx, p.b);
    }
}

void Scene2::build() {
    nodes.clear();
    prim_index.resize(prims.size());
    std::iota(prim_index.begin(), prim_index.end(), 0u);
    std::vector<vec2> mn(prims.size()), mx(prims.size()), cen(prims.size());
    for (size_t i = 0; i < prims.size(); ++i) {
        prim_bounds(prims[i], mn[i], mx[i]);
        cen[i] = (mn[i] + mx[i]) * 0.5f;
    }
    nodes.push_back({});
    struct Item {
        int node, first, count;
    };
    std::vector<Item> stack{{0, 0, int(prims.size())}};
    while (!stack.empty()) {
        Item it = stack.back();
        stack.pop_back();
        vec2 bmin(1e30f, 1e30f), bmax(-1e30f, -1e30f), cmin = bmin, cmax = bmax;
        for (int i = it.first; i < it.first + it.count; ++i) {
            uint32_t p = prim_index[i];
            grow(bmin, bmax, mn[p]);
            grow(bmin, bmax, mx[p]);
            grow(cmin, cmax, cen[p]);
        }
        const float pad = 1e-5f;
        BvhNode2& nd = nodes[it.node];
        nd.bmin = bmin - vec2(pad, pad);
        nd.bmax = bmax + vec2(pad, pad);
        if (it.count <= 4) {
            nd.left_or_first = it.first;
            nd.count = it.count;
            continue;
        }
        int axis = (cmax.x - cmin.x) >= (cmax.y - cmin.y) ? 0 : 1;
        float split = axis == 0 ? 0.5f * (cmin.x + cmax.x) : 0.5f * (cmin.y + cmax.y);
        auto* beg = prim_index.data() + it.first;
        auto* mid = std::partition(beg, beg + it.count, [&](uint32_t p) { return (axis == 0 ? cen[p].x : cen[p].y) < split; });
        int left = int(mid - beg);
        if (left == 0 || left == it.count) {  // all centroids equal on this axis: median split
            left = it.count / 2;
            std::nth_element(beg, beg + left, beg + it.count,
                             [&](uint32_t a, uint32_t b) { return (axis == 0 ? cen[a].x : cen[a].y) < (axis == 0 ? cen[b].x : cen[b].y); });
        }
        int l = int(nodes.size());
        nodes[it.node].left_or_first = l;
        nodes[it.node].count = 0;
        nodes.push_back({});
        nodes.push_back({});
        stack.push_back({l, it.first, left});
        stack.push_back({l + 1, it.first + left, it.count - left});
    }
    built = true;
}

bool Scene2::refit() {
    if (!built || nodes.empty() || prims.empty() || prim_index.size() != prims.size()) return false;
    const float pad = 1e-5f;  // as build()
    // build() appends children after their parent: bottom-up is reverse order.
    for (size_t k = nodes.size(); k-- > 0;) {
        BvhNode2& nd = nodes[k];
        vec2 bmin(1e30f, 1e30f), bmax(-1e30f, -1e30f);
        if (nd.count > 0) {
            for (int i = nd.left_or_first; i < nd.left_or_first + nd.count; ++i) {
                vec2 mn, mx;
                prim_bounds(prims[prim_index[size_t(i)]], mn, mx);
                grow(bmin, bmax, mn);
                grow(bmin, bmax, mx);
            }
            nd.bmin = bmin - vec2(pad, pad);
            nd.bmax = bmax + vec2(pad, pad);
        } else {
            const BvhNode2& l = nodes[size_t(nd.left_or_first)];
            const BvhNode2& r = nodes[size_t(nd.left_or_first) + 1];
            grow(bmin, bmax, l.bmin);
            grow(bmin, bmax, l.bmax);
            grow(bmin, bmax, r.bmin);
            grow(bmin, bmax, r.bmax);
            nd.bmin = bmin;
            nd.bmax = bmax;
        }
    }
    return true;
}

bool Scene2::contains(int shape, vec2 p) const {
    const Shape2& sh = shapes[shape];
    if (p.x < sh.bmin.x || p.y < sh.bmin.y || p.x > sh.bmax.x || p.y > sh.bmax.y) return false;
    if (sh.kind == Shape2::Circle) {
        const Prim2& c = prims[sh.first_prim];
        return length(p - c.a) < c.b.x;
    }
    if (sh.kind == Shape2::Segment) return false;
    bool in = false;
    for (uint32_t i = sh.first_prim; i < sh.first_prim + sh.prim_count; ++i) {
        vec2 a = prims[i].a, b = prims[i].b;
        if ((a.y > p.y) != (b.y > p.y)) {
            float x = a.x + (p.y - a.y) / (b.y - a.y) * (b.x - a.x);
            if (p.x < x) in = !in;
        }
    }
    return in;
}

static float shape_area(const Scene2& s, int i) {
    const Shape2& sh = s.shapes[i];
    if (sh.kind == Shape2::Circle) return kPi * s.prims[sh.first_prim].b.x * s.prims[sh.first_prim].b.x;
    double a = 0;
    for (uint32_t k = sh.first_prim; k < sh.first_prim + sh.prim_count; ++k) a += cross(s.prims[k].a, s.prims[k].b);
    return float(std::fabs(0.5 * a));
}

std::vector<int> Scene2::media_at(vec2 p) const {
    std::vector<std::pair<float, int>> found;
    for (size_t i = 0; i < shapes.size(); ++i) {
        int m = shapes[i].material;
        if (m < 0 || m >= int(materials.size()) || materials[m].kind != Surf::Glass) continue;
        if (contains(int(i), p)) found.push_back({shape_area(*this, int(i)), m});
    }
    std::sort(found.begin(), found.end(), [](auto& a, auto& b) { return a.first > b.first; });
    std::vector<int> out;
    for (auto& f : found)
        if (out.size() < 4) out.push_back(f.second);
    return out;
}

static bool box_hit(const BvhNode2& n, vec2 o, vec2 inv, float tmax) {
    float tx1 = (n.bmin.x - o.x) * inv.x, tx2 = (n.bmax.x - o.x) * inv.x;
    float ty1 = (n.bmin.y - o.y) * inv.y, ty2 = (n.bmax.y - o.y) * inv.y;
    float t0 = std::fmax(std::fmin(tx1, tx2), std::fmin(ty1, ty2));
    float t1 = std::fmin(std::fmax(tx1, tx2), std::fmax(ty1, ty2));
    return t1 >= std::fmax(t0, 0.0f) && t0 < tmax;
}

constexpr float kTMin = 1e-6f, kEdgeSlack = 1e-5f;

// Ray vs primitive; returns t (or a negative value) and the outward normal.
static float hit_prim(const Prim2& p, vec2 o, vec2 d, vec2& n) {
    if (p.kind == 1) {
        vec2 oc = o - p.a;
        float r = p.b.x;
        float b = dot(oc, d), c = dot(oc, oc) - r * r;
        float disc = b * b - c;
        if (disc < 0) return -1;
        float sq = std::sqrt(disc);
        float t = -b - sq;
        if (t <= kTMin) t = -b + sq;
        if (t <= kTMin) return -1;
        n = normalize(o + d * t - p.a);
        return t;
    }
    vec2 e = p.b - p.a;
    float denom = cross(d, e);
    float el = length(e);
    if (std::fabs(denom) < 1e-9f * el) return -1;  // parallel (grazing along the edge)
    vec2 ao = p.a - o;
    float t = cross(ao, e) / denom;
    float s = cross(ao, d) / denom;
    if (!(t > kTMin) || s < -kEdgeSlack || s > 1.0f + kEdgeSlack) return -1;
    n = vec2(e.y, -e.x) / el;
    return t;
}

bool intersect(const Scene2& s, const Ray2& r, Hit2& hit, float tmax) {
    if (!s.built) const_cast<Scene2&>(s).build();
    if (s.nodes.empty() || s.prims.empty()) return false;
    vec2 d = r.d;
    vec2 inv(d.x != 0 ? 1.0f / d.x : 1e30f, d.y != 0 ? 1.0f / d.y : 1e30f);
    float best = tmax;
    int best_prim = -1;
    vec2 best_n;
    int stack[64];
    int sp = 0;
    stack[sp++] = 0;
    while (sp > 0) {
        const BvhNode2& nd = s.nodes[stack[--sp]];
        if (!box_hit(nd, r.o, inv, best)) continue;
        if (nd.count > 0) {
            for (int i = nd.left_or_first; i < nd.left_or_first + nd.count; ++i) {
                uint32_t pi = s.prim_index[i];
                vec2 n;
                float t = hit_prim(s.prims[pi], r.o, d, n);
                if (t > 0 && t < best) {
                    best = t;
                    best_prim = int(pi);
                    best_n = n;
                }
            }
        } else if (sp < 62) {
            stack[sp++] = nd.left_or_first;
            stack[sp++] = nd.left_or_first + 1;
        }
    }
    if (best_prim < 0) return false;
    const Prim2& p = s.prims[best_prim];
    hit.t = best;
    hit.prim = best_prim;
    hit.shape = p.shape;
    hit.material = s.shapes[p.shape].material;
    if (p.kind == 2) {  // two-sided: normal faces the ray
        if (dot(best_n, d) > 0) best_n = -best_n;
        hit.inside = false;
    } else {
        hit.inside = dot(best_n, d) > 0;
    }
    hit.n = best_n;
    return true;
}

// ---- Sampling -------------------------------------------------------------------------

uint32_t hash_u32(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}
uint32_t hash3(uint32_t a, uint32_t b, uint32_t c) { return hash_u32(a ^ hash_u32(b ^ hash_u32(c + 0x9e3779b9u))); }
float u01(uint32_t h) { return float(h >> 8) * (1.0f / 16777216.0f); }

constexpr uint32_t kR2a = 3242174889u, kR2b = 2447445413u;  // 2^32 / plastic-number powers

std::vector<LightSetup2> setup_lights(const Scene2& s, uint32_t N, float& total_power) {
    std::vector<LightSetup2> out(s.lights.size());
    total_power = 0;
    for (auto& l : s.lights) total_power += std::fmax(l.power, 0.0f);
    if (total_power <= 0 || N == 0) {
        for (auto& o : out) o.ray_count = 0;
        return out;
    }
    // Largest-remainder split of the rays by power (deterministic).
    std::vector<double> want(s.lights.size());
    uint32_t used = 0;
    for (size_t i = 0; i < s.lights.size(); ++i) {
        want[i] = double(N) * std::fmax(s.lights[i].power, 0.0f) / total_power;
        out[i].ray_count = uint32_t(want[i]);
        used += out[i].ray_count;
    }
    std::vector<size_t> order(s.lights.size());
    std::iota(order.begin(), order.end(), size_t(0));
    std::stable_sort(order.begin(), order.end(),
                     [&](size_t a, size_t b) { return want[a] - std::floor(want[a]) > want[b] - std::floor(want[b]); });
    for (size_t i = 0; used < N && i < order.size(); ++i, ++used) out[order[i]].ray_count++;
    vec3 norm = spectral_white_norm();
    uint32_t first = 0;
    for (size_t i = 0; i < s.lights.size(); ++i) {
        const Light2& l = s.lights[i];
        LightSetup2& o = out[i];
        o.first_ray = first;
        first += o.ray_count;
        o.weight = o.ray_count ? float((double(std::fmax(l.power, 0.0f)) / o.ray_count) / (double(total_power) / N)) : 0.0f;
        float T = l.temperature_k > 0 ? l.temperature_k : 6504.0f;
        double acc[3] = {0, 0, 0};
        const int n = 400;
        for (int k = 0; k < n; ++k) {
            float lam = kLambdaMin + (kLambdaMax - kLambdaMin) * (k + 0.5f) / n;
            vec3 c = wavelength_to_linear_srgb_raw(lam) * planck_relative(lam, T);
            acc[0] += c.x, acc[1] += c.y, acc[2] += c.z;
        }
        vec3 avg = vec3(float(acc[0] / n), float(acc[1] / n), float(acc[2] / n)) / norm;
        float sT = 1.0f / std::fmax(luminance(avg), 1e-6f);
        o.color_spectral = l.tint * sT / norm;
        o.color_rgb = l.tint * avg * sT;
        std::vector<int> media = s.media_at(l.pos);
        o.media_count = int(media.size());
        for (int k = 0; k < o.media_count; ++k) o.media[k] = media[k];
    }
    return out;
}

Ray2 emit_ray(const Scene2& s, const std::vector<LightSetup2>& ls, uint32_t index, uint32_t seed, vec3& color, int& light) {
    light = -1;
    for (size_t i = 0; i < ls.size(); ++i)
        if (index >= ls[i].first_ray && index < ls[i].first_ray + ls[i].ray_count) light = int(i);
    Ray2 r{};
    color = vec3(0, 0, 0);
    if (light < 0) return r;
    const Light2& l = s.lights[light];
    const LightSetup2& o = ls[light];
    uint32_t k = index - o.first_ray;
    float u0 = (float(k) + 0.5f) / float(o.ray_count);
    uint32_t off = hash3(seed, uint32_t(light), 0x51EDu);
    float u1 = u01(k * kR2a + off);
    float u2 = u01(k * kR2b + hash_u32(off));
    vec2 dir = normalize(l.dir);
    float base = std::atan2(dir.y, dir.x);
    float ang;
    r.o = l.pos;
    if (l.kind == Light2::Point) {
        ang = 2.0f * kPi * u0;
    } else if (l.kind == Light2::Spot) {
        ang = base + l.spread * (2.0f * u0 - 1.0f);
        r.o = l.pos + perp(dir) * (l.width * beam_offset(u1, l.softness));
    } else {
        r.o = l.pos + perp(dir) * (l.width * beam_offset(u0, l.softness));
        ang = base + l.spread * (2.0f * u1 - 1.0f);
    }
    r.d = vec2(std::cos(ang), std::sin(ang));
    r.power = 1.0f;
    if (l.spectral) {
        r.lambda_nm = kLambdaMin + (kLambdaMax - kLambdaMin) * u2;
        float T = l.temperature_k > 0 ? l.temperature_k : 6504.0f;
        color = o.color_spectral * wavelength_to_linear_srgb_raw(r.lambda_nm) * planck_relative(r.lambda_nm, T);
    } else {
        r.lambda_nm = 0;
        color = o.color_rgb;
    }
    color *= o.weight;
    return r;
}

constexpr int kMaxReliefCrossings = 64;  // same cap on the GPU
constexpr float kReliefGlassBend = 0.12f;  // glass relief: fraction of (n - 1) that bends rays
// Flat face of a relief under grazing light (g2d_trace.comp: relief_shade with N = +z).
constexpr float kReliefFaceDiffuse = 0.5f * 0.4472136f;

static float medium_ior(const Scene2& s, const int* st, int n, float lambda) {
    return n > 0 ? ior_at(s.materials[st[n - 1]], lambda) : 1.0f;
}

void trace_path(const Scene2& s, Ray2 ray, vec3 color, const int* media, int media_count, int max_bounces, uint32_t seed,
                uint32_t index, std::vector<PathSeg2>& segs, std::vector<HitEvent2>* hits, float tfar) {
    int st[4];
    int sn = 0;
    for (int i = 0; i < media_count && sn < 4; ++i) st[sn++] = media[i];
    vec3 w = color * ray.power;
    vec2 o = ray.o, d = normalize(ray.d);
    int rel = -1, crossings = 0;  // relief shape under the ray; relief edges crossed
    for (int b = 0; b <= max_bounces;) {
        Hit2 h;
        bool hit = intersect(s, Ray2{o, d, ray.lambda_nm, 1}, h, tfar);
        float t = hit ? h.t : tfar;
        segs.push_back({o, o + d * t, w, b, rel});
        if (!hit || b == max_bounces) break;
        vec2 p = o + d * t;
        if (s.shapes[h.shape].relief > 0) {  // light passes over a relief: no bounce
            rel = h.inside ? -1 : h.shape;
            const Material2& rm = s.materials[h.material];
            if (rm.kind == Surf::Glass) {  // thin glass relief: its bevel bends the light a little
                float nr = 1.0f + (ior_at(rm, ray.lambda_nm) - 1.0f) * kReliefGlassBend;
                vec2 nf = h.inside ? -h.n : h.n, out;
                if (refract2(d, nf, h.inside ? nr : 1.0f / nr, out)) d = out;
            }
            o = p + d * kRayEps;
            if (++crossings > kMaxReliefCrossings) break;
            continue;
        }
        const Material2& m = s.materials[h.material];
        vec2 nf = h.inside ? -h.n : h.n;  // faces the incoming ray
        float r0 = u01(hash3(seed ^ 0xA511E9B3u, index, uint32_t(b)));
        HitEvent2 ev;
        ev.p = p;
        ev.n_face = nf;
        ev.d = d;
        ev.weight = w;
        ev.shape = h.shape;
        ev.kind = m.kind;
        ev.deposit = vec3(0, 0, 0);
        bool stop = false;
        switch (m.kind) {
        case Surf::Absorber:
        case Surf::Emissive:
            stop = true;
            break;
        case Surf::Diffuse: {
            ev.deposit = w * m.albedo;
            float sn_ = 2.0f * r0 - 1.0f;
            float cs = std::sqrt(std::fmax(0.0f, 1.0f - sn_ * sn_));
            d = normalize(nf * cs + perp(nf) * sn_);
            w = w * m.albedo;
            o = p + nf * kRayEps;
            break;
        }
        case Surf::Mirror: {
            ev.deposit = w * m.albedo;
            ev.specular = true;
            vec2 nr = normalize(nf + perp(nf) * (m.roughness * (2.0f * r0 - 1.0f)));
            vec2 nd = reflect(d, nr);
            if (dot(nd, nf) <= 1e-4f) nd = reflect(d, nf);
            d = normalize(nd);
            w = w * m.albedo;
            o = p + nf * kRayEps;
            break;
        }
        case Surf::Glass: {
            const Prim2& pr = s.prims[h.prim];
            float cos_i = std::fmin(1.0f, std::fmax(0.0f, -dot(d, nf)));
            if (pr.kind == 2) {  // thin glass sheet: reflect or pass straight
                float F = fresnel_dielectric(cos_i, 1.0f, ior_at(m, ray.lambda_nm));
                F = 1.0f - (1.0f - F) * (1.0f - F);  // two faces
                ev.deposit = w * F;
                ev.specular = true;
                if (r0 < F) {
                    d = reflect(d, nf);
                    o = p + nf * kRayEps;
                } else {
                    w = w * m.albedo;
                    o = p - nf * kRayEps;
                }
                break;
            }
            bool entering = !h.inside;
            float n1, n2;
            int idx = -1;
            for (int i = 0; i < sn; ++i)
                if (st[i] == h.material) idx = i;
            if (entering) {
                n1 = medium_ior(s, st, sn, ray.lambda_nm);
                n2 = ior_at(m, ray.lambda_nm);
            } else {
                n1 = ior_at(m, ray.lambda_nm);
                int tmp[4];
                int tn = 0;
                for (int i = 0; i < sn; ++i)
                    if (i != idx) tmp[tn++] = st[i];
                n2 = medium_ior(s, tmp, tn, ray.lambda_nm);
            }
            float F = fresnel_dielectric(cos_i, n1, n2);
            if (entering) {
                ev.deposit = w * F;
                ev.specular = true;
            }
            vec2 out;
            if (r0 < F || !refract2(d, nf, n1 / n2, out)) {
                d = normalize(reflect(d, nf));
                o = p + nf * kRayEps;
            } else {
                d = out;
                o = p - nf * kRayEps;
                if (entering) {
                    if (sn < 4) st[sn++] = h.material;
                    w = w * m.albedo;
                } else if (idx >= 0) {
                    for (int i = idx; i + 1 < sn; ++i) st[i] = st[i + 1];
                    --sn;
                }
            }
            break;
        }
        }
        if (hits && (ev.deposit.x > 0 || ev.deposit.y > 0 || ev.deposit.z > 0)) hits->push_back(ev);
        if (stop) break;
        if (std::fmax(w.x, std::fmax(w.y, w.z)) < 1e-4f) break;
        ++b;
    }
}

// ---- Reference renderer ---------------------------------------------------------------

namespace {
struct Raster {
    int W, H;
    std::vector<float>& img;
    void add(int x, int y, vec3 v) {
        if (x < 0 || y < 0 || x >= W || y >= H) return;
        float* p = &img[(size_t(y) * W + x) * 3];
        p[0] += v.x, p[1] += v.y, p[2] += v.z;
    }
};

// Liang-Barsky clip of a->b to [0,W]x[0,H].
bool clip(vec2& a, vec2& b, float W, float H) {
    float t0 = 0, t1 = 1;
    vec2 d = b - a;
    float p[4] = {-d.x, d.x, -d.y, d.y}, q[4] = {a.x, W - a.x, a.y, H - a.y};
    for (int i = 0; i < 4; ++i) {
        if (p[i] == 0) {
            if (q[i] < 0) return false;
            continue;
        }
        float r = q[i] / p[i];
        if (p[i] < 0) t0 = std::fmax(t0, r);
        else t1 = std::fmin(t1, r);
        if (t0 > t1) return false;
    }
    vec2 a2 = a + d * t0, b2 = a + d * t1;
    a = a2;
    b = b2;
    return true;
}

// Deposits weight * length (pixels) along the segment. wu: split between two rows/columns.
void raster_segment(Raster& R, vec2 a, vec2 b, vec3 w, bool wu) {
    if (!clip(a, b, float(R.W), float(R.H))) return;
    vec2 d = b - a;
    bool xmajor = std::fabs(d.x) >= std::fabs(d.y);
    if (!xmajor) {  // swap axes
        std::swap(a.x, a.y);
        std::swap(b.x, b.y);
        std::swap(d.x, d.y);
    }
    if (a.x > b.x) {
        std::swap(a, b);
        d = -d;
    }
    if (d.x < 1e-6f) return;
    float slope = d.y / d.x, sec = std::sqrt(1.0f + slope * slope);
    int lim = xmajor ? R.W : R.H;
    int c0 = int(std::floor(a.x)), c1 = std::min(int(std::floor(b.x)), lim - 1);
    for (int c = std::max(c0, 0); c <= c1; ++c) {
        float lo = std::fmax(float(c), a.x), hi = std::fmin(float(c + 1), b.x);
        float ov = hi - lo;
        if (ov <= 0) continue;
        float y = a.y + (0.5f * (lo + hi) - a.x) * slope;
        vec3 v = w * (ov * sec);
        if (wu) {
            float yy = y - 0.5f, r0 = std::floor(yy), f = yy - r0;
            int r = int(r0);
            if (xmajor) {
                R.add(c, r, v * (1 - f));
                R.add(c, r + 1, v * f);
            } else {
                R.add(r, c, v * (1 - f));
                R.add(r + 1, c, v * f);
            }
        } else {
            int r = int(std::floor(y));
            if (xmajor) R.add(c, r, v);
            else R.add(r, c, v);
        }
    }
}
}  // namespace

// Bevel shading of one hit: what a viewer above the plane sees on the rounded rim.
// Shared with the GPU (g2d_common.glsl: bevel_response).
static vec3 bevel_response(const Material2& m, Surf kind, vec3 deposit, vec2 nf, vec2 d, float s, float bevel, float height) {
    float nx = nf.x, ny = nf.y, nz = 0.0f;
    if (bevel > 0) {
        float u = std::fmin(std::fmax(s / bevel, 0.0f), 1.0f);
        float q = 1.0f - u;
        float slope = (height / bevel) * q / std::sqrt(std::fmax(1.0f - q * q, 1e-4f));
        float inv = 1.0f / std::sqrt(slope * slope + 1.0f);
        nx = nf.x * slope * inv;
        ny = nf.y * slope * inv;
        nz = inv;
    }
    float lx = -d.x, ly = -d.y;
    float diff = std::fmax(0.0f, nx * lx + ny * ly);
    float hl = 1.0f / std::sqrt(lx * lx + ly * ly + 1.0f);
    float ndh = std::fmax(0.0f, (nx * lx + ny * ly + nz) * hl);
    float e = std::fmin(256.0f, 2.0f / (m.roughness * m.roughness + 0.004f));
    float spec = std::pow(ndh, e) * (e + 2.0f) * 0.125f;
    if (kind == Surf::Diffuse) return deposit * diff;
    if (kind == Surf::Mirror) return deposit * (0.2f * diff + spec);
    return deposit * spec;  // glass glint
}

std::vector<float> render_reference(const Scene2& s, const Camera2& cam, const RenderSettings2& rs_in) {
    if (!validate_scene(s) || !validate_settings(rs_in, cam)) return {};
    RenderSettings2 rs = rs_in;
    rs.width = std::max(rs.width, 1);
    rs.height = std::max(rs.height, 1);
    rs.max_bounces = std::max(rs.max_bounces, 0);
    const int div = rs.quality == Quality::Realtime ? 2 : 1;
    const int W = rs.width, H = rs.height;
    const int Wa = (W + div - 1) / div, Ha = (H + div - 1) / div;
    const float k = float(H) / cam.height_m, ka = k / float(div);
    const float left = cam.center.x - 0.5f * float(W) / k, top = cam.center.y + 0.5f * float(H) / k;
    std::vector<float> acc(size_t(Wa) * Ha * 3, 0.0f);
    Raster R{Wa, Ha, acc};
    if (!s.built) const_cast<Scene2&>(s).build();
    float P = 0;
    const uint32_t N = uint32_t(std::max(rs.rays_per_frame, 1));
    auto ls = setup_lights(s, N, P);
    const bool wu = rs.quality == Quality::Offline;
    auto to_px = [&](vec2 p) { return vec2((p.x - left) * ka, (top - p.y) * ka); };
    std::vector<PathSeg2> segs;
    std::vector<HitEvent2> hits;
    const float tfar = 4.0f * (float(W) + float(H)) / k + 1000.0f;
    for (uint32_t i = 0; i < N; ++i) {
        vec3 c;
        int li;
        Ray2 r = emit_ray(s, ls, i, rs.seed, c, li);
        if (li < 0) continue;
        segs.clear();
        hits.clear();
        trace_path(s, r, c, ls[li].media, ls[li].media_count, rs.max_bounces, rs.seed, i, segs, &hits, tfar);
        if (rs.haze > 0)
            for (auto& sg : segs) {
                vec3 wgt = sg.weight * rs.haze;
                if (sg.relief >= 0) {  // face of a relief, flat approximation of the GPU shading
                    const Shape2& rsh = s.shapes[sg.relief];
                    wgt = wgt * s.materials[rsh.material].albedo * (rsh.relief * kReliefFaceDiffuse);
                }
                raster_segment(R, to_px(sg.a), to_px(sg.b), wgt, wu);
            }
        for (auto& ev : hits) {
            const Shape2& sh = s.shapes[ev.shape];
            if (sh.kind == Shape2::Segment) continue;
            const Material2& m = s.materials[sh.material];
            float depth = std::fmin(sh.bevel, 0.1f);  // as g2d_trace.comp: deposit_bevel
            int steps = depth * ka >= 1.0f ? std::min(int(std::ceil(depth * ka)), 64) : 2;
            vec2 pp = to_px(ev.p);
            vec2 in(-ev.n_face.x, ev.n_face.y);  // inward, pixel space (y down)
            for (int j = 0; j < steps; ++j) {
                float spx = j + 0.5f;
                vec2 q = pp + in * spx;
                int x = int(std::floor(q.x)), y = int(std::floor(q.y));
                if (x < 0 || y < 0 || x >= Wa || y >= Ha) break;
                vec2 world(left + (x + 0.5f) / ka, top - (y + 0.5f) / ka);
                if (!s.contains(ev.shape, world)) {
                    if (j == 0) continue;  // the hit pixel may straddle the edge
                    break;
                }
                vec3 v = bevel_response(m, ev.kind, ev.deposit, ev.n_face, ev.d, spx / ka, sh.bevel, sh.height);
                R.add(x, y, v * rs.surface_gain);
            }
        }
    }
    const float scale = P * ka / float(N);
    std::vector<float> out(size_t(W) * H * 3);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            vec3 v;
            if (div == 1) {
                const float* p = &acc[(size_t(y) * Wa + x) * 3];
                v = vec3(p[0], p[1], p[2]);
            } else {  // bilinear, as the resolve shader
                float fx = (x + 0.5f) / div - 0.5f, fy = (y + 0.5f) / div - 0.5f;
                int x0 = int(std::floor(fx)), y0 = int(std::floor(fy));
                float tx = fx - x0, ty = fy - y0;
                v = vec3(0, 0, 0);
                for (int j = 0; j < 2; ++j)
                    for (int i = 0; i < 2; ++i) {
                        int xx = std::clamp(x0 + i, 0, Wa - 1), yy = std::clamp(y0 + j, 0, Ha - 1);
                        float wgt = (i ? tx : 1 - tx) * (j ? ty : 1 - ty);
                        const float* p = &acc[(size_t(yy) * Wa + xx) * 3];
                        v += vec3(p[0], p[1], p[2]) * wgt;
                    }
            }
            float* o = &out[(size_t(y) * W + x) * 3];
            o[0] = v.x * scale, o[1] = v.y * scale, o[2] = v.z * scale;
        }
    return out;
}

}  // namespace d3::g2d
