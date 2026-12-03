// Built-in demo scenes (camera: 9 m tall, 16:9 -> x in [-8, 8], y in [-4.5, 4.5]).
#include "d3/g2d/demo_scenes.h"

#include <cmath>
#include <cstdio>

#include "d3/g2d/text.h"

namespace d3::g2d {

namespace {

int glass(Scene2& s, float ior, float abbe, vec3 tint = vec3(0.995f, 0.995f, 0.995f)) {
    Material2 m;
    m.kind = Surf::Glass;
    m.ior_d = ior;
    m.abbe = abbe;
    m.albedo = tint;
    return s.add_material(m);
}
int diffuse(Scene2& s, vec3 albedo) {
    Material2 m;
    m.kind = Surf::Diffuse;
    m.albedo = albedo;
    return s.add_material(m);
}
int metal(Scene2& s, vec3 albedo, float roughness) {
    Material2 m;
    m.kind = Surf::Mirror;
    m.albedo = albedo;
    m.roughness = roughness;
    return s.add_material(m);
}
Polygon2 rect(vec2 c, vec2 half, float angle = 0) {
    float cs = std::cos(angle), sn = std::sin(angle);
    Polygon2 p;
    vec2 corners[4] = {vec2(-half.x, -half.y), vec2(half.x, -half.y), vec2(half.x, half.y), vec2(-half.x, half.y)};
    for (vec2 v : corners) p.pts.push_back(c + vec2(v.x * cs - v.y * sn, v.x * sn + v.y * cs));
    return p;
}
Polygon2 triangle(vec2 c, float side, float angle = 0) {
    Polygon2 p;
    float r = side / std::sqrt(3.0f);
    for (int i = 0; i < 3; ++i) {
        float a = angle + kPi * 0.5f + i * 2.0f * kPi / 3.0f;
        p.pts.push_back(c + vec2(std::cos(a), std::sin(a)) * r);
    }
    return p;
}
Light2 beam(vec2 pos, vec2 dir, float width, float power, bool spectral, float temp = 6504.0f) {
    Light2 l;
    l.kind = Light2::Beam;
    l.pos = pos;
    l.dir = normalize(dir);
    l.width = width;
    l.spread = 0.0015f;
    l.power = power;
    l.spectral = spectral;
    l.temperature_k = temp;
    return l;
}
const char* default_font() {
    static const char* cands[] = {"C:\\Windows\\Fonts\\seguibl.ttf", "C:\\Windows\\Fonts\\arialbd.ttf",
                                  "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"};
    for (const char* c : cands)
        if (FILE* f = std::fopen(c, "rb")) {
            std::fclose(f);
            return c;
        }
    return "";
}


// KINEX word in the splash layout; returns the shape id (-1: font missing).
int add_word(Scene2& s, int material, float bevel, float height, const std::string& font_path) {
    std::string f = font_path.empty() ? default_font() : font_path;
    auto polys = text_to_polygons("KINEX", f, 1.0f, 0.002f);
    if (polys.empty()) return -1;
    vec2 mn, mx;
    polygons_bounds(polys, mn, mx);
    float scale = kSplashWordWidth / (mx.x - mn.x);
    for (auto& p : polys)
        for (vec2& v : p.pts) v = (v - mn) * scale;
    polygons_bounds(polys, mn, mx);
    translate_polygons(polys, vec2(-0.5f * (mn.x + mx.x), kSplashWordCenterY - 0.5f * (mn.y + mx.y)));
    return s.add_polygon(polys, material, bevel, height);
}

float smooth01(float x) {
    x = std::fmin(std::fmax(x, 0.0f), 1.0f);
    return x * x * (3.0f - 2.0f * x);
}
// Ease-out: fast start, gentle drift towards the end (keeps moving until the last frame).
float ease_out(float x) {
    x = std::fmin(std::fmax(x, 0.0f), 1.0f);
    return 1.0f - (1.0f - x) * (1.0f - x) * (1.0f - x);
}
// Fade in from black over `dur` seconds, as an exposure offset in EV.
float fade_ev(float t, float dur) { return std::log2(std::fmax(smooth01(t / dur), 1.0f / 4096.0f)); }

Light2 aimed_beam(vec2 target, float angle, float dist, float width, float power, bool spectral, float temp) {
    vec2 d(std::cos(angle), std::sin(angle));
    Light2 l = beam(target - d * dist, d, width, power, spectral, temp);
    return l;
}

}  // namespace

std::vector<std::string> demo_scene_names() { return {"prism", "mirror", "glass", "kinex"}; }

bool build_demo_scene(const std::string& name, float t, DemoScene& out, const std::string& font_path) {
    out = DemoScene{};
    Scene2& s = out.scene;
    out.camera = Camera2{vec2(0, 0), 9.0f};
    const float deg = kPi / 180.0f;
    if (name == "prism") {
        // White beam in haze -> flint-like prism (strong dispersion) -> spectral fan that
        // sweeps over metal letters from left to right.
        int letters = metal(s, vec3(0.95f, 0.93f, 0.90f), 0.22f);
        int g = glass(s, 1.62f, 6.0f);
        int word = add_word(s, letters, 0.075f, 0.09f, font_path);
        if (word < 0) return false;
        s.set_relief(word, 30.0f);
        const vec2 pc(-6.75f, 1.40f);
        const float side = 1.25f;
        s.add_polygon({triangle(pc, side, 0.0f)}, g, 0.03f, 0.03f);
        // Aim at the middle of the left face (apex up: the fan leaves the right face).
        const float r = side / std::sqrt(3.0f);
        vec2 apex = pc + vec2(0.0f, r), left = pc + vec2(-0.5f * side, -0.5f * r);
        vec2 target = (apex + left) * 0.5f;
        float a_in = (32.0f + 18.0f * ease_out(t / 2.5f)) * deg;
        Light2 b = aimed_beam(target, a_in, 4.0f, 0.10f, 1.0f, true, 6504.0f);
        b.softness = 0.7f;
        s.add_light(b);
        out.exposure_ev = -0.5f + fade_ev(t, 0.7f);
        out.haze = 0.16f;
        out.ambient = 0.10f * smooth01((t - 0.2f) / 1.4f);
        out.surface_gain = 1.0f;
        out.glow = 0.35f;
        return true;
    }
    if (name == "mirror") {
        // Beam from the lower left -> flat mirror -> up to a convex mirror -> a diverging
        // cone that swings up onto the metal letters (all mirrors on the far left).
        int letters = metal(s, vec3(0.95f, 0.92f, 0.86f), 0.22f);
        int m = metal(s, vec3(0.96f, 0.96f, 0.96f), 0.0f);
        int word = add_word(s, letters, 0.075f, 0.09f, font_path);
        if (word < 0) return false;
        s.set_relief(word, 30.0f);
        // Geometry solved backwards for a horizontal cone axis.
        const vec2 C(-6.95f, 0.35f);
        const float R = 0.6f;
        const float phi = -40.0f * deg;
        const vec2 n(std::cos(phi), std::sin(phi));
        const vec2 P = C + n * R;
        const vec2 r(1.0f, 0.0f);
        const vec2 d = r - n * (2.0f * dot(r, n));  // incoming direction at P
        const float my = -3.35f;
        const vec2 M = P - d * ((P.y - my) / d.y);  // flat mirror centre
        const vec2 sdir = normalize(vec2(1.0f, -0.12f));  // source direction
        const vec2 nm = normalize(d - sdir);              // flat mirror normal
        // Convex mirror: a polished steel ball (the bevel spans the whole radius, so the
        // resolve shades it as a sphere).
        s.add_circle(C, R, m, 0.97f * R, R);
        s.add_segment(M - perp(nm) * 0.45f, M + perp(nm) * 0.45f, m, 0.05f);
        // Shifting the beam sideways moves its hit point on the convex mirror: the cone
        // swings from below the word up onto it, then drifts slowly.
        float shift = -0.075f + 0.098f * ease_out(t / 2.5f);
        Light2 b = beam(M - sdir * 3.0f + perp(sdir) * shift, sdir, 0.07f, 1.0f, false, 5200.0f);
        b.softness = 0.7f;
        s.add_light(b);
        out.exposure_ev = -0.5f + fade_ev(t, 0.7f);
        out.haze = 0.12f;
        out.ambient = 0.10f * smooth01((t - 0.2f) / 1.4f);
        out.glow = 0.15f;
        return true;
    }
    if (name == "glass") {
        // Glass letters; a warm light drifting behind them along the word, refracted into
        // caustics and caught by the rims.
        int g = glass(s, 1.52f, 30.0f, vec3(0.99f, 0.995f, 1.0f));
        int word = add_word(s, g, 0.11f, 0.10f, font_path);
        if (word < 0) return false;
        s.set_relief(word, 8.0f);
        // A warm lamp off the left edge, its cone drifting down over the word.
        float u = ease_out(t / 2.5f);
        Light2 p;
        p.kind = Light2::Spot;
        p.pos = vec2(-10.5f, kSplashWordCenterY + 0.9f - 1.1f * u);
        float aim = (-3.0f + 3.5f * u) * deg;
        p.dir = vec2(std::cos(aim), std::sin(aim));
        p.spread = 8.5f * deg;
        p.width = 0.5f;
        p.softness = 1.0f;
        p.power = 1.0f;
        p.temperature_k = 3000.0f;
        p.spectral = true;
        s.add_light(p);
        out.exposure_ev = -0.5f + fade_ev(t, 0.7f);
        out.haze = 0.3f;
        out.ambient = 0.10f * smooth01((t - 0.2f) / 1.4f);
        out.surface_gain = 1.0f;
        out.glow = 0.35f;
        return true;
    }
    if (name == "kinex") {
        int letters = metal(s, vec3(0.92f, 0.88f, 0.80f), 0.25f);
        int word = add_word(s, letters, 0.10f, 0.10f, font_path);
        if (word < 0) return false;
        s.set_relief(word, 3.0f);
        int g = glass(s, 1.62f, 11.0f);
        s.add_polygon({triangle(vec2(-6.2f, 2.6f), 1.6f, 0.2f)}, g, 0.04f, 0.04f);
        s.add_light(beam(vec2(-9.0f, 1.9f), vec2(1, 0.30f), 0.08f, 1.0f, true));
        Light2 spot;
        spot.kind = Light2::Spot;
        spot.pos = vec2(-3.0f + 6.0f * std::sin(0.4f * t), -4.4f);
        spot.dir = vec2(0, 1);
        spot.spread = 0.5f;
        spot.width = 0.2f;
        spot.power = 0.7f;
        spot.temperature_k = 4200.0f;
        spot.spectral = false;
        s.add_light(spot);
        out.exposure_ev = -1.5f;
        return true;
    }
    return false;
}

}  // namespace d3::g2d
