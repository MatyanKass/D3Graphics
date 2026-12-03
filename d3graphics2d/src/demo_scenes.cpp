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

}  // namespace

std::vector<std::string> demo_scene_names() { return {"prism", "mirror", "glass", "kinex"}; }

bool build_demo_scene(const std::string& name, float t, DemoScene& out, const std::string& font_path) {
    out = DemoScene{};
    Scene2& s = out.scene;
    out.camera = Camera2{vec2(0, 0), 9.0f};
    if (name == "prism") {
        int g = glass(s, 1.62f, 11.0f);
        int wall = diffuse(s, vec3(0.30f, 0.30f, 0.30f));
        s.add_polygon({triangle(vec2(-2.0f, -0.35f), 3.2f)}, g, 0.05f, 0.05f);
        s.add_polygon({rect(vec2(8.3f, 0), vec2(0.5f, 6))}, wall);
        s.add_light(beam(vec2(-9.0f, -1.55f + 0.05f * std::sin(t)), vec2(1, 0.25f), 0.10f, 1.0f, true));
        out.exposure_ev = -2.0f;
        return true;
    }
    if (name == "mirror") {
        int m = metal(s, vec3(0.95f, 0.95f, 0.95f), 0.0f);
        int wall = diffuse(s, vec3(0.30f, 0.30f, 0.30f));
        s.add_segment(vec2(-3.6f, -3.4f), vec2(-0.6f, -3.4f), m, 0.05f);
        s.add_circle(vec2(2.6f, 1.3f), 0.8f, m, 0.06f, 0.06f);
        s.add_polygon({rect(vec2(8.3f, 0), vec2(0.5f, 6))}, wall);
        float a = -0.46f + 0.03f * std::sin(t);
        s.add_light(beam(vec2(-9.0f, 3.0f), vec2(std::cos(a), std::sin(a)), 0.12f, 1.0f, false, 5600.0f));
        out.exposure_ev = -2.0f;
        return true;
    }
    if (name == "glass") {
        int g = glass(s, 1.52f, 40.0f);
        int g2 = glass(s, 1.70f, 25.0f, vec3(0.97f, 0.99f, 1.0f));
        int wall = diffuse(s, vec3(0.45f, 0.45f, 0.45f));
        s.add_circle(vec2(-1.2f, 0.2f), 1.5f, g, 0.05f, 0.05f);
        s.add_polygon({rect(vec2(2.8f, -0.4f), vec2(0.6f, 1.8f), 0.35f)}, g2, 0.05f, 0.05f);
        s.add_polygon({rect(vec2(8.3f, 0), vec2(0.5f, 6))}, wall);
        Light2 p;
        p.kind = Light2::Point;
        p.pos = vec2(-5.5f + 0.8f * std::cos(t), -0.4f + 0.9f * std::sin(t));
        p.power = 0.6f;
        p.temperature_k = 3200.0f;
        p.spectral = true;
        s.add_light(p);
        s.add_light(beam(vec2(-9.0f, 1.2f), vec2(1, -0.08f), 0.06f, 0.4f, true));
        out.exposure_ev = -1.0f;
        return true;
    }
    if (name == "kinex") {
        std::string f = font_path.empty() ? default_font() : font_path;
        auto polys = text_to_polygons("KINEX", f, 1.0f, 0.002f);
        if (polys.empty()) return false;
        vec2 mn, mx;
        polygons_bounds(polys, mn, mx);
        float scale = 9.6f / (mx.x - mn.x);  // ~60% of the 16 m frame
        for (auto& p : polys)
            for (vec2& v : p.pts) v = (v - mn) * scale;
        polygons_bounds(polys, mn, mx);
        translate_polygons(polys, vec2(-0.5f * (mn.x + mx.x), 0.27f - 0.5f * (mn.y + mx.y)));
        int letters = metal(s, vec3(0.92f, 0.88f, 0.80f), 0.25f);
        int g = glass(s, 1.62f, 11.0f);
        s.add_polygon(polys, letters, 0.10f, 0.10f);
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
