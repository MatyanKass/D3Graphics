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
// Ease-in-out (cosine): zero velocity at 0 and 1; scenes run it over more than the clip so the
// light is still drifting on the last frame.
float ease_io(float x) {
    x = std::fmin(std::fmax(x, 0.0f), 1.0f);
    return 0.5f - 0.5f * std::cos(kPi * x);
}
// Fade in from black over `dur` seconds, as an exposure offset in EV.
float fade_ev(float t, float dur) { return std::log2(std::fmax(smooth01(t / dur), 1.0f / 4096.0f)); }

Light2 aimed_beam(vec2 target, float angle, float dist, float width, float power, bool spectral, float temp) {
    vec2 d(std::cos(angle), std::sin(angle));
    Light2 l = beam(target - d * dist, d, width, power, spectral, temp);
    return l;
}

}  // namespace

std::vector<std::string> demo_scene_names() { return {"prism", "mirror", "glass", "oled", "crimson", "kinex"}; }

bool build_demo_scene(const std::string& name, float t, DemoScene& out, const std::string& font_path) {
    out = DemoScene{};
    Scene2& s = out.scene;
    out.camera = Camera2{vec2(0, 0), 9.0f};
    const float deg = kPi / 180.0f;
    if (name == "prism") {
        // A wide, soft white beam rising from the lower left -> a large flint-like prism
        // (strong dispersion) near minimum deviation -> a fan that is white near the prism
        // (lights the K) and opens into a rainbow over the word, rising slowly all clip long.
        // The beam is narrower than the prism face it hits (no light past the corners).
        int letters = metal(s, vec3(0.95f, 0.93f, 0.90f), 0.22f);
        int g = glass(s, 1.62f, 6.0f);
        int word = add_word(s, letters, 0.075f, 0.09f, font_path);
        if (word < 0) return false;
        s.set_relief(word, 30.0f);
        const float u = ease_io(t / 3.0f);
        const vec2 pc(-6.6f, kSplashWordCenterY + 0.12f);
        const float side = 2.7f;
        const float rot = 18.0f * deg;
        s.add_polygon({triangle(pc, side, rot)}, g, 0.035f, 0.035f);
        const float r = side / std::sqrt(3.0f);
        vec2 apex = pc + vec2(-std::sin(rot), std::cos(rot)) * r;
        vec2 left = pc + vec2(std::cos(rot + 210.0f * deg), std::sin(rot + 210.0f * deg)) * r;
        vec2 target = apex * 0.42f + left * 0.58f;
        float a_in = (38.0f + 10.0f * u) * deg;
        Light2 b = aimed_beam(target, a_in, 7.0f, 1.5f, 1.0f, true, 6504.0f);
        b.softness = 1.0f;
        s.add_light(b);
        out.exposure_ev = -0.5f + fade_ev(t, 0.7f);
        out.haze = 0.16f;
        out.ambient = 0.16f * smooth01((t - 0.2f) / 1.4f);
        out.surface_gain = 1.0f;
        out.glow = 0.35f;
        return true;
    }
    if (name == "mirror") {
        // Periscope feed -> a polished steel ball (convex mirror) -> a wide cool cone that
        // covers the whole word; beside it a narrow warm glint whose hit point slides over
        // the ball, so a golden sheet sweeps down across the steel letters all clip long.
        int letters = metal(s, vec3(0.95f, 0.92f, 0.86f), 0.22f);
        int m = metal(s, vec3(0.96f, 0.96f, 0.96f), 0.0f);
        int word = add_word(s, letters, 0.075f, 0.09f, font_path);
        if (word < 0) return false;
        s.set_relief(word, 30.0f);
        const vec2 C(-6.9f, kSplashWordCenterY);
        const float R = 0.6f;
        s.add_circle(C, R, m, 0.97f * R, R);
        // Periscope feed: a horizontal beam low on the left edge -> a 45-degree flat mirror ->
        // up into the ball, which throws it right as a cone (axis solved backwards).
        const vec2 d(0.0f, 1.0f);                         // riser direction (flat mirror -> ball)
        const vec2 n = normalize(vec2(1.0f, 0.0f) - d);  // ball normal where the cone axis is horizontal
        const vec2 P = C + n * R;
        const float my = kSplashWordCenterY - 2.0f;
        const vec2 M = P - d * ((P.y - my) / d.y);  // flat mirror centre
        const vec2 sdir(1.0f, 0.0f);
        const vec2 nm = normalize(d - sdir);
        s.add_segment(M - perp(nm) * 0.32f, M + perp(nm) * 0.32f, m, 0.045f);
        Light2 b = beam(M - sdir * 4.0f, sdir, 0.14f, 1.0f, false, 8000.0f);
        b.softness = 1.0f;
        s.add_light(b);
        float gshift = 0.035f - 0.065f * ease_io(t / 2.8f);
        Light2 gl = beam(M - sdir * 4.0f + perp(sdir) * gshift, sdir, 0.04f, 1.0f, false, 3800.0f);
        gl.softness = 1.0f;
        s.add_light(gl);
        out.exposure_ev = 0.2f + fade_ev(t, 0.7f);
        out.haze = 0.06f;
        out.ambient = 0.12f * smooth01((t - 0.2f) / 1.4f);
        out.glow = 0.12f;
        return true;
    }
    if (name == "glass") {
        // Glass letters between two lamps: a warm one off the left edge and a cool one off the
        // right edge, drifting in opposite directions. Their light refracts through the
        // letters into crossing streaks with dispersion fringes, and the rims catch both. A low
        // index keeps the refracted streaks near the word (calm bands above and below).
        int g = glass(s, 1.3f, 8.0f, vec3(0.99f, 0.995f, 1.0f));
        int word = add_word(s, g, 0.11f, 0.10f, font_path);
        if (word < 0) return false;
        s.set_relief(word, 14.0f);
        float u = ease_io(t / 3.0f);
        auto lamp = [&](float x, float y, float aim_deg, vec3 tint, float temp, float power) {
            Light2 p;
            p.kind = Light2::Spot;
            p.pos = vec2(x, y);
            float aim = aim_deg * deg;
            p.dir = vec2(std::cos(aim), std::sin(aim));
            p.spread = 5.5f * deg;
            p.width = 0.5f;
            p.softness = 1.0f;
            p.power = power;
            p.temperature_k = temp;
            p.tint = tint;
            p.spectral = true;
            s.add_light(p);
        };
        const float cy = kSplashWordCenterY;
        // Warm: from upper left drifting down; cool: from lower right drifting up.
        lamp(-10.5f, cy + 0.5f - 0.9f * u, -3.0f + 3.0f * u, vec3(1.0f, 0.78f, 0.55f), 3000.0f, 1.0f);
        lamp(10.5f, cy - 0.5f + 0.9f * u, 177.0f + 3.0f * u, vec3(0.55f, 0.8f, 1.0f), 9000.0f, 0.9f);
        out.exposure_ev = fade_ev(t, 0.7f);
        out.haze = 0.2f;
        out.ambient = 0.08f * smooth01((t - 0.2f) / 1.4f);
        out.surface_gain = 1.0f;
        out.glow = 0.35f;
        return true;
    }
    if (name == "oled") {
        // Pure black, violet light: a soft violet wash from the left keeps the dark metal
        // letters readable, a narrow bright scan beam from the same point swings over the
        // word like a damped pendulum, and the afterglow smears its light over a few frames.
        int letters = metal(s, vec3(0.80f, 0.78f, 0.86f), 0.18f);
        int word = add_word(s, letters, 0.075f, 0.09f, font_path);
        if (word < 0) return false;
        s.set_relief(word, 18.0f);
        const vec3 violet(0.62f, 0.22f, 1.0f);
        const vec2 src(-10.0f, kSplashWordCenterY);
        Light2 wash;
        wash.kind = Light2::Spot;
        wash.pos = src;
        float wa = (1.0f - 2.0f * ease_io(t / 3.0f)) * deg;
        wash.dir = vec2(std::cos(wa), std::sin(wa));
        wash.spread = 6.0f * deg;
        wash.width = 1.2f;
        wash.softness = 1.0f;
        wash.power = 0.6f;
        wash.spectral = false;
        wash.tint = violet;
        s.add_light(wash);
        // Scan: down, back up, settling near the centre, still moving on the last frame.
        float sweep = 7.0f * std::cos(kPi * t / 1.1f) * std::exp(-0.35f * t);
        Light2 scan;
        scan.kind = Light2::Spot;
        scan.pos = src;
        float sa = sweep * deg;
        scan.dir = vec2(std::cos(sa), std::sin(sa));
        scan.spread = 1.2f * deg;
        scan.width = 0.12f;
        scan.softness = 1.0f;
        scan.power = 0.6f;
        scan.spectral = false;
        scan.tint = vec3(0.75f, 0.35f, 1.0f);
        s.add_light(scan);
        out.exposure_ev = fade_ev(t, 0.7f);
        out.haze = 0.05f;
        out.ambient = 0.05f * smooth01((t - 0.2f) / 1.4f);
        out.surface_gain = 1.0f;
        out.glow = 0.45f;
        out.afterglow = 0.965f;
        return true;
    }
    if (name == "crimson") {
        // Deep red ("Bagryanets"): polished metal letters between two soft cones at word
        // height, deep crimson from the left and a hotter scarlet from the right, tilting in
        // opposite directions so their overlap slides over the letters; the bevels catch
        // crimson on one side and red-orange on the other.
        int letters = metal(s, vec3(0.96f, 0.93f, 0.90f), 0.2f);
        int word = add_word(s, letters, 0.075f, 0.09f, font_path);
        if (word < 0) return false;
        s.set_relief(word, 18.0f);
        float u = ease_io(t / 3.0f);
        auto lamp = [&](vec2 pos, float aim_deg, float spread, vec3 tint, float power) {
            Light2 p;
            p.kind = Light2::Spot;
            p.pos = pos;
            float a = aim_deg * deg;
            p.dir = vec2(std::cos(a), std::sin(a));
            p.spread = spread * deg;
            p.width = 1.2f;
            p.softness = 1.0f;
            p.power = power;
            p.spectral = false;
            p.tint = tint;
            s.add_light(p);
        };
        const float cy = kSplashWordCenterY;
        lamp(vec2(-10.5f, cy + 0.7f - 1.2f * u), -4.0f + 6.0f * u, 7.0f, vec3(1.0f, 0.02f, 0.05f), 1.0f);
        lamp(vec2(10.5f, cy - 0.7f + 1.2f * u), 176.0f + 6.0f * u, 7.0f, vec3(1.0f, 0.14f, 0.04f), 0.7f);
        out.exposure_ev = -0.4f + fade_ev(t, 0.7f);
        out.haze = 0.06f;
        out.ambient = 0.06f * smooth01((t - 0.2f) / 1.4f);
        out.surface_gain = 1.0f;
        out.glow = 0.25f;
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
