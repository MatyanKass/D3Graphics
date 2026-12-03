// d3graphics2d CPU reference: optics formulas, intersection robustness, transport.
#include <cmath>

#include "d3/g2d/optics.h"
#include "g2d_test.h"

using namespace d3::g2d;

static bool finite(vec2 v) { return std::isfinite(v.x) && std::isfinite(v.y); }
static bool finite(vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

G2D_TEST(snell_45deg_glass) {
    const float a = 45.0f * d3::kDegToRad;
    vec2 d(std::sin(a), -std::cos(a));  // going down, 45 degrees from the normal
    vec2 n(0, 1);
    vec2 out;
    G2D_CHECK(refract2(d, n, 1.0f / 1.5f, out));
    float angle = std::asin(std::fabs(out.x));
    G2D_NEAR(angle, std::asin(std::sin(a) / 1.5f), 1e-5);
    G2D_NEAR(length(out), 1.0, 1e-5);
    G2D_CHECK(out.y < 0);
}

G2D_TEST(fresnel_normal_incidence) {
    G2D_NEAR(fresnel_dielectric(1.0f, 1.0f, 1.5f), 0.04, 1e-4);
    G2D_NEAR(fresnel_dielectric(1.0f, 1.5f, 1.0f), 0.04, 1e-4);
    // Grazing: everything reflects.
    G2D_NEAR(fresnel_dielectric(0.0f, 1.0f, 1.5f), 1.0, 1e-4);
}

G2D_TEST(tir_returns_false) {
    const float a = 60.0f * d3::kDegToRad;
    vec2 d(std::sin(a), -std::cos(a));
    vec2 out(7, 7);
    G2D_CHECK(!refract2(d, vec2(0, 1), 1.5f / 1.0f, out));
    G2D_CHECK(out.x == 7 && out.y == 7);
    G2D_NEAR(fresnel_dielectric(std::cos(a), 1.5f, 1.0f), 1.0, 1e-6);
}

G2D_TEST(ior_dispersion_order) {
    Material2 g;
    g.kind = Surf::Glass;
    g.ior_d = 1.5168f;
    g.abbe = 64.17f;  // N-BK7
    G2D_CHECK(ior_at(g, 450) > ior_at(g, 550));
    G2D_CHECK(ior_at(g, 550) > ior_at(g, 650));
    G2D_NEAR(ior_at(g, kLambdaD), 1.5168, 1e-5);
    // Abbe number reproduced: (nd - 1) / (nF - nC).
    G2D_NEAR((ior_at(g, kLambdaD) - 1) / (ior_at(g, kLambdaF) - ior_at(g, kLambdaC)), 64.17, 0.05);
    G2D_NEAR(ior_at(g, 0), 1.5168, 1e-6);  // not spectral
    // BK7 at 486 nm is ~1.5224.
    G2D_NEAR(ior_at(g, kLambdaF), 1.5224, 1.5e-3);
}

G2D_TEST(white_sums_to_gray) {
    vec3 sum(0, 0, 0);
    const int n = 4000;
    for (int i = 0; i < n; ++i) {
        float l = kLambdaMin + (kLambdaMax - kLambdaMin) * (i + 0.5f) / n;
        vec3 c = wavelength_to_linear_srgb(l);
        G2D_CHECK(c.x >= 0 && c.y >= 0 && c.z >= 0);
        sum += c;
    }
    sum = sum / float(n);
    G2D_NEAR(sum.x, 1.0, 0.01);
    G2D_NEAR(sum.y, 1.0, 0.01);
    G2D_NEAR(sum.z, 1.0, 0.01);
    // Hues in the right places.
    vec3 r = wavelength_to_linear_srgb(650), g = wavelength_to_linear_srgb(530), b = wavelength_to_linear_srgb(450);
    G2D_CHECK(r.x > r.y && r.x > r.z);
    G2D_CHECK(g.y > g.x && g.y > g.z);
    G2D_CHECK(b.z > b.x && b.z > b.y);
    // Blackbody weighting: 1 at 6504 K, warm light is red-heavy.
    G2D_NEAR(planck_relative(450, 6504), 1.0, 1e-5);
    G2D_CHECK(planck_relative(650, 3000) > planck_relative(450, 3000));
}

G2D_TEST(mirror_reflection_angle) {
    Scene2 s;
    Material2 m;
    m.kind = Surf::Mirror;
    m.albedo = vec3(1, 1, 1);
    int mid = s.add_material(m);
    s.add_segment(vec2(-2, 0), vec2(2, 0), mid);
    s.build();
    Ray2 r{vec2(-1, 1), normalize(vec2(1, -1))};
    Hit2 h;
    G2D_CHECK(intersect(s, r, h));
    vec2 p = r.o + r.d * h.t;
    G2D_NEAR(p.x, 0, 1e-5);
    G2D_NEAR(p.y, 0, 1e-5);
    G2D_NEAR(h.n.y, 1, 1e-6);  // facing the ray
    std::vector<PathSeg2> segs;
    trace_path(s, r, vec3(1, 1, 1), nullptr, 0, 2, 1, 0, segs, nullptr, 10.0f);
    G2D_CHECK(segs.size() == 2);
    if (segs.size() == 2) {
        vec2 d = normalize(segs[1].b - segs[1].a);
        G2D_NEAR(d.x, std::sqrt(0.5), 1e-5);
        G2D_NEAR(d.y, std::sqrt(0.5), 1e-5);
        G2D_NEAR(segs[1].weight.x, 1.0, 1e-6);
    }
}

// Review focus 1: rays exactly at polygon vertices / along edges: no NaN, no leaks.
G2D_TEST(light2d_grazing_vertex_no_nan) {
    Scene2 s;
    Material2 ab;
    ab.kind = Surf::Absorber;
    int abs_id = s.add_material(ab);
    Material2 gl;
    gl.kind = Surf::Glass;
    gl.ior_d = 1.5f;
    gl.abbe = 20;
    gl.albedo = vec3(1, 1, 1);
    int glass_id = s.add_material(gl);
    // Closed absorbing box around everything.
    s.add_polygon({Polygon2{{vec2(-3, -3), vec2(3, -3), vec2(3, 3), vec2(-3, 3)}}}, abs_id);
    // A glass diamond with vertices on the axes and a glass triangle.
    s.add_polygon({Polygon2{{vec2(1, 0), vec2(2, 1), vec2(1, 2), vec2(0, 1)}}}, glass_id);
    s.add_polygon({Polygon2{{vec2(-2, -2), vec2(-0.5f, -2), vec2(-2, -0.5f)}}}, glass_id);
    s.build();

    std::vector<vec2> origins = {vec2(0, 0), vec2(-1, 1), vec2(1, 1) /*inside diamond*/, vec2(-1.8f, -1.8f) /*inside tri*/};
    std::vector<vec2> targets = {vec2(1, 0), vec2(2, 1), vec2(1, 2), vec2(0, 1), vec2(3, 3), vec2(-3, 3), vec2(3, -3),
                                 vec2(-3, -3), vec2(-2, -2), vec2(-0.5f, -2), vec2(-2, -0.5f), vec2(0, 2), vec2(2, 2)};
    int paths = 0;
    for (vec2 o : origins) {
        std::vector<int> media = s.media_at(o);
        auto check_path = [&](vec2 dir) {
            Ray2 r{o, normalize(dir), 550.0f, 1.0f};
            for (uint32_t i = 0; i < 16; ++i) {
                std::vector<PathSeg2> segs;
                trace_path(s, r, vec3(1, 1, 1), media.data(), int(media.size()), 32, 7, i, segs, nullptr, 100.0f);
                ++paths;
                G2D_CHECK(!segs.empty());
                for (auto& sg : segs) {
                    G2D_CHECK(finite(sg.a) && finite(sg.b) && finite(sg.weight));
                    // Nothing leaves the closed box.
                    G2D_CHECK(std::fabs(sg.b.x) <= 3.001f && std::fabs(sg.b.y) <= 3.001f);
                    G2D_CHECK(sg.weight.x <= 1.0f + 1e-5f && sg.weight.y <= 1.0f + 1e-5f && sg.weight.z <= 1.0f + 1e-5f);
                }
            }
        };
        for (vec2 t : targets) {
            if (length(t - o) < 1e-6f) continue;
            check_path(t - o);
        }
        // Along the edges of the diamond (collinear grazing).
        check_path(vec2(1, 1));
        check_path(vec2(-1, 1));
        // A fan of rays.
        for (int k = 0; k < 720; ++k) {
            float a = k * (2 * d3::kPi / 720);
            check_path(vec2(std::cos(a), std::sin(a)));
        }
    }
    G2D_CHECK(paths > 1000);
}

// Review focus 2: TIR inside glass, glass letter inside a glass block: energy never grows.
G2D_TEST(light2d_tir_energy_conserved) {
    Scene2 s;
    Material2 gl;
    gl.kind = Surf::Glass;
    gl.ior_d = 1.5f;
    gl.abbe = 30;
    gl.albedo = vec3(1, 1, 1);
    int glass = s.add_material(gl);
    Material2 dense = gl;
    dense.ior_d = 1.9f;
    int dense_id = s.add_material(dense);
    s.add_circle(vec2(0, 0), 2.0f, glass);
    // A "letter" of denser glass inside the block, with a hole.
    s.add_polygon({Polygon2{{vec2(-0.6f, -0.8f), vec2(0.6f, -0.8f), vec2(0.6f, 0.8f), vec2(-0.6f, 0.8f)}},
                   Polygon2{{vec2(-0.2f, -0.3f), vec2(-0.2f, 0.3f), vec2(0.2f, 0.3f), vec2(0.2f, -0.3f)}}},
                  dense_id);
    s.build();
    G2D_CHECK(s.media_at(vec2(0.4f, 0)).size() == 2);  // block + letter
    G2D_CHECK(s.media_at(vec2(0.0f, 0)).size() == 1);  // in the hole: block only
    G2D_CHECK(s.media_at(vec2(3.0f, 0)).empty());

    // 1) Pure TIR in the circle: a chord ray at 60 deg incidence keeps all of its energy.
    {
        vec2 o(0, -std::sin(60.0f * d3::kDegToRad) * 2.0f + 0.0f);
        o = vec2(-1.9f, 1.0f);  // inside, outside the letter
        Ray2 r{vec2(0, 1.75f), vec2(1, 0), 550.0f, 1.0f};
        int media[1] = {glass};
        std::vector<PathSeg2> segs;
        trace_path(s, r, vec3(1, 1, 1), media, 1, 40, 3, 0, segs, nullptr, 100.0f);
        G2D_CHECK(segs.size() >= 10);  // bounces around by TIR
        for (auto& sg : segs) {
            G2D_CHECK(finite(sg.weight));
            G2D_NEAR(sg.weight.x, 1.0, 1e-5);
            G2D_CHECK(length(sg.a) <= 2.0f + 1e-3f && length(sg.b) <= 2.0f + 1e-3f);
        }
    }
    // 2) Rays from inside the letter in every direction: weight never above 1, no NaN.
    int media2[2] = {glass, dense_id};
    for (int k = 0; k < 360; ++k) {
        float a = k * d3::kDegToRad + 0.0123f;
        Ray2 r{vec2(0.4f, 0.1f), vec2(std::cos(a), std::sin(a)), 430.0f + k, 1.0f};
        for (uint32_t i = 0; i < 8; ++i) {
            std::vector<PathSeg2> segs;
            trace_path(s, r, vec3(1, 1, 1), media2, 2, 64, 11, i + k * 8, segs, nullptr, 50.0f);
            for (auto& sg : segs) {
                G2D_CHECK(finite(sg.a) && finite(sg.b) && finite(sg.weight));
                G2D_CHECK(sg.weight.x <= 1.0f + 1e-5f);
            }
        }
    }
}

G2D_TEST(beam_lights_length_energy) {
    // A beam crossing the view and dying in an absorber: total image energy = P * L * k^2 * haze.
    Scene2 s;
    Material2 ab;
    ab.kind = Surf::Absorber;
    int a = s.add_material(ab);
    s.add_polygon({Polygon2{{vec2(2, -2), vec2(3, -2), vec2(3, 2), vec2(2, 2)}}}, a);
    Light2 l;
    l.kind = Light2::Beam;
    l.pos = vec2(-3, 0.1f);
    l.dir = vec2(1, 0);
    l.width = 0.5f;
    l.power = 2.0f;
    l.spectral = false;
    s.add_light(l);
    s.build();
    Camera2 cam{vec2(0, 0), 8.0f};
    RenderSettings2 rs;
    rs.width = 320;
    rs.height = 180;
    rs.rays_per_frame = 1 << 14;
    rs.quality = Quality::Offline;
    rs.haze = 1.0f;
    std::vector<float> img = render_reference(s, cam, rs);
    double sum[3] = {0, 0, 0};
    for (size_t i = 0; i < img.size(); i += 3)
        for (int c = 0; c < 3; ++c) sum[c] += img[i + c];
    double k = 180.0 / 8.0;
    double expect = 2.0 * 5.0 * k * k;  // L = 5 m (x -3 -> 2)
    double lum = 0.2126 * sum[0] + 0.7152 * sum[1] + 0.0722 * sum[2];
    G2D_NEAR(lum / expect, 1.0, 0.01);
    // Light is only inside the beam rows.
    int y_in = int(90 - 0.1 * k), y_out = int(90 - 1.0 * k);
    G2D_CHECK(img[(size_t(y_in) * 320 + 100) * 3 + 1] > 0);
    G2D_CHECK(img[(size_t(y_out) * 320 + 100) * 3 + 1] == 0);
    // Nothing behind the absorber (x > 2 m -> column > 160 + 2k).
    G2D_CHECK(img[(size_t(y_in) * 320 + 160 + int(2.3 * k)) * 3 + 1] == 0);
}

G2D_TEST(prism_disperses_spectrum) {
    // White beam through a dispersive prism: red bends less than blue.
    Scene2 s;
    Material2 gl;
    gl.kind = Surf::Glass;
    gl.ior_d = 1.6f;
    gl.abbe = 11;
    gl.albedo = vec3(1, 1, 1);
    int g = s.add_material(gl);
    s.add_polygon({Polygon2{{vec2(-1, -0.8f), vec2(1, -0.8f), vec2(0, 1)}}}, g);
    s.build();
    auto exit_dir = [&](float lambda) {
        Ray2 r{vec2(-3, -0.6f), normalize(vec2(1, 0.32f)), lambda, 1};
        std::vector<PathSeg2> segs;
        // Index chosen so that the Fresnel coin flips pick transmission (checked below).
        for (uint32_t i = 0; i < 64; ++i) {
            segs.clear();
            trace_path(s, r, vec3(1, 1, 1), nullptr, 0, 4, 5, i, segs, nullptr, 10.0f);
            if (segs.size() >= 3) {
                vec2 d = normalize(segs[2].b - segs[2].a);
                if (segs[2].a.x > -0.5f) return std::atan2(d.y, d.x);
            }
        }
        return 99.0f;
    };
    float red = exit_dir(650), blue = exit_dir(450);
    G2D_CHECK(red < 10 && blue < 10);
    G2D_CHECK(blue < red - 0.02f);  // blue is bent further down (towards the base)
}

// One Fresnel split at a glass surface: every path carries at most the input weight, the
// reflected share matches F and the expected energy after the split equals the input
// (reflection and transmission are chosen, never both carried at full weight).
G2D_TEST(fresnel_split_energy_conserved) {
    Scene2 s;
    Material2 gl;
    gl.kind = Surf::Glass;
    gl.ior_d = 1.5f;
    gl.abbe = 0;
    gl.albedo = vec3(1, 1, 1);
    int g = s.add_material(gl);
    s.add_polygon({Polygon2{{vec2(-5, -1), vec2(5, -1), vec2(5, 0), vec2(-5, 0)}}}, g);
    s.build();
    const float inc = 70.0f * d3::kDegToRad;  // grazing-ish: F is large (~0.17)
    vec2 d(std::sin(inc), -std::cos(inc));
    Ray2 r{vec2(-1, 1), d, 0, 1};
    const float F = fresnel_dielectric(std::cos(inc), 1.0f, 1.5f);
    const int n = 20000;
    int reflected = 0;
    double energy = 0;
    for (int i = 0; i < n; ++i) {
        std::vector<PathSeg2> segs;
        trace_path(s, r, vec3(1, 1, 1), nullptr, 0, 1, 3, uint32_t(i), segs, nullptr, 20.0f);
        G2D_CHECK(segs.size() == 2);
        if (segs.size() < 2) return;
        for (auto& sg : segs) G2D_CHECK(sg.weight.x <= 1.0f + 1e-6f);
        vec2 dir = normalize(segs[1].b - segs[1].a);
        if (dir.y > 0) ++reflected;
        energy += segs[1].weight.x;
    }
    G2D_NEAR(double(reflected) / n, F, 0.01);
    G2D_NEAR(energy / n, 1.0, 1e-6);  // clear glass: each path keeps weight 1, R + T = 1
}

// A relief (logo letters) lets light pass over it: same direction and weight, the segment
// over it is tagged, and crossing it does not use up a bounce.
G2D_TEST(relief_passes_light_without_bounce) {
    Scene2 s;
    Material2 metal;
    metal.kind = Surf::Mirror;
    metal.albedo = vec3(0.9f, 0.9f, 0.9f);
    int m = s.add_material(metal);
    int letter = s.add_polygon({Polygon2{{vec2(1, -1), vec2(2, -1), vec2(2, 1), vec2(1, 1)}}}, m, 0.1f, 0.1f);
    s.set_relief(letter, 5.0f);
    s.add_segment(vec2(4, -1), vec2(4, 1), m);  // a real mirror behind it
    s.build();
    Ray2 r{vec2(0, 0.2f), vec2(1, 0), 0, 1};
    std::vector<PathSeg2> segs;
    trace_path(s, r, vec3(1, 1, 1), nullptr, 0, 1, 1, 0, segs, nullptr, 20.0f);
    // air -> over the letter -> air -> mirror -> back (one bounce)
    G2D_CHECK(segs.size() >= 4);
    if (segs.size() < 4) return;
    G2D_CHECK(segs[0].relief == -1 && segs[1].relief == letter && segs[2].relief == -1);
    G2D_NEAR(segs[1].a.x, 1.0, 1e-3);
    G2D_NEAR(segs[1].b.x, 2.0, 1e-3);
    for (int i = 0; i < 3; ++i) {
        G2D_NEAR(segs[i].weight.x, 1.0, 1e-6);
        G2D_NEAR(normalize(segs[i].b - segs[i].a).y, 0.0, 1e-6);
    }
    G2D_CHECK(normalize(segs[3].b - segs[3].a).x < -0.99f);  // reflected by the mirror
    G2D_NEAR(segs[3].weight.x, 0.9, 1e-5);
}

// A glass relief bends light only a little and disperses it; energy is unchanged.
G2D_TEST(glass_relief_bends_and_disperses) {
    Scene2 s;
    Material2 gl;
    gl.kind = Surf::Glass;
    gl.ior_d = 1.6f;
    gl.abbe = 10;
    gl.albedo = vec3(1, 1, 1);
    int g = s.add_material(gl);
    int tri = s.add_polygon({Polygon2{{vec2(1, -1), vec2(3, -1), vec2(2, 1)}}}, g, 0.05f, 0.05f);
    s.set_relief(tri, 4.0f);
    s.build();
    auto exit_dir = [&](float lambda) {
        std::vector<PathSeg2> segs;
        trace_path(s, Ray2{vec2(0, -0.2f), vec2(1, 0), lambda, 1}, vec3(1, 1, 1), nullptr, 0, 4, 1, 0, segs, nullptr, 20.0f);
        G2D_CHECK(segs.size() == 3);
        for (auto& sg : segs) G2D_NEAR(sg.weight.x, 1.0, 1e-6);
        return normalize(segs.back().b - segs.back().a);
    };
    vec2 b = exit_dir(450), r = exit_dir(650);
    G2D_CHECK(b.y < -0.01f && r.y < -0.01f);    // bent towards the base
    G2D_CHECK(b.y > -0.3f);                     // but only a little (thin relief)
    G2D_CHECK(b.y < r.y);                       // blue bends more
}

// Soft gamut mapping keeps yellow and cyan (no hard R/G/B bands) and never goes negative.
G2D_TEST(spectrum_keeps_yellow_and_cyan) {
    vec3 y = wavelength_to_linear_srgb(580), c = wavelength_to_linear_srgb(490);
    G2D_CHECK(y.x > 0.5f * y.y && y.y > 0.5f * y.x && y.z < 0.25f * y.y);  // R ~ G, little B
    G2D_CHECK(c.y > 0.3f * c.z && c.z > 0.3f * c.y && c.x < 0.5f * c.y);  // G ~ B, little R
    for (float l = kLambdaMin; l <= kLambdaMax; l += 1.0f) {
        vec3 v = wavelength_to_linear_srgb_raw(l);
        G2D_CHECK(v.x >= 0 && v.y >= 0 && v.z >= 0);
    }
}

// Beam profile: monotone, inside [-0.5, 0.5], symmetric; soft = triangular.
G2D_TEST(beam_offset_profile) {
    for (float soft : {0.0f, 0.5f, 1.0f}) {
        float prev = -1;
        for (int i = 0; i < 1000; ++i) {
            float u = (i + 0.5f) / 1000, o = beam_offset(u, soft);
            G2D_CHECK(o >= -0.5f && o <= 0.5f && o >= prev);
            G2D_NEAR(o, -beam_offset(1 - u, soft), 1e-5);
            prev = o;
        }
    }
    G2D_NEAR(beam_offset(0.125f, 1.0f), -0.25, 1e-6);  // triangle: a quarter of the mass at -0.25
}

// Scene data and settings from untrusted project files: oversized or non-finite input is
// refused with a message (nothing added), never passed on to the renderers.
G2D_TEST(g2d_rejects_oversized_and_nonfinite_input) {
    const float nan = std::nanf(""), inf = INFINITY;
    Scene2 s;
    Material2 ok;
    int m = s.add_material(ok);
    G2D_CHECK(m == 0);
    // Materials.
    Material2 bad = ok;
    bad.ior_d = nan;
    G2D_CHECK(s.add_material(bad) == -1 && !s.error.empty());
    bad = ok;
    bad.albedo = vec3(1, inf, 1);
    G2D_CHECK(s.add_material(bad) == -1);
    bad = ok;
    bad.kind = Surf(77);
    G2D_CHECK(s.add_material(bad) == -1);
    G2D_CHECK(s.materials.size() == 1);
    // Shapes: non-finite points, radius, sizes, unknown material.
    G2D_CHECK(s.add_polygon({Polygon2{{vec2(0, 0), vec2(1, 0), vec2(nan, 1)}}}, m) == -1);
    G2D_CHECK(s.add_polygon({Polygon2{{vec2(0, 0), vec2(1e9f, 0), vec2(0, 1)}}}, m) == -1);
    G2D_CHECK(s.add_polygon({Polygon2{{vec2(0, 0), vec2(1, 0), vec2(0, 1)}}}, 5) == -1);  // no material 5
    G2D_CHECK(s.add_polygon({Polygon2{{vec2(0, 0), vec2(1, 0), vec2(0, 1)}}}, m, inf) == -1);
    G2D_CHECK(s.add_circle(vec2(0, 0), inf, m) == -1);
    G2D_CHECK(s.add_circle(vec2(0, 0), -1.0f, m) == -1);
    G2D_CHECK(s.add_circle(vec2(nan, 0), 1.0f, m) == -1);
    G2D_CHECK(s.add_segment(vec2(0, 0), vec2(inf, 0), m) == -1);
    G2D_CHECK(s.add_segment(vec2(0, 0), vec2(1, 0), m, nan) == -1);
    G2D_CHECK(s.shapes.empty() && s.prims.empty());
    // Oversized: too many contours, too many points in a contour.
    std::vector<Polygon2> many(Limits2::kMaxContours + 1, Polygon2{{vec2(0, 0), vec2(1, 0), vec2(0, 1)}});
    G2D_CHECK(s.add_polygon(many, m) == -1);
    Polygon2 huge;
    huge.pts.resize(size_t(Limits2::kMaxContourPoints) + 1);
    for (size_t i = 0; i < huge.pts.size(); ++i) {
        float a = 6.2831853f * float(i) / float(huge.pts.size());
        huge.pts[i] = vec2(std::cos(a), std::sin(a));
    }
    G2D_CHECK(s.add_polygon({huge}, m) == -1);
    std::printf("  last error: %s\n", s.error.c_str());
    G2D_CHECK(s.shapes.empty());
    // Valid geometry still goes in.
    G2D_CHECK(s.add_polygon({Polygon2{{vec2(0, 0), vec2(1, 0), vec2(0, 1)}}}, m, 0.05f) == 0);
    // Lights: non-finite, zero direction, too many.
    Light2 l;
    l.kind = Light2::Beam;
    l.pos = vec2(-3, 0.3f);
    l.width = 0.2f;
    Light2 lb = l;
    lb.pos = vec2(nan, 0);
    G2D_CHECK(!s.add_light(lb));
    lb = l;
    lb.dir = vec2(0, 0);
    G2D_CHECK(!s.add_light(lb));
    lb = l;
    lb.power = inf;
    G2D_CHECK(!s.add_light(lb));
    lb = l;
    lb.spread = nan;
    G2D_CHECK(!s.add_light(lb));
    for (int i = 0; i < Limits2::kMaxLights; ++i) G2D_CHECK(s.add_light(l));
    G2D_CHECK(!s.add_light(l));
    G2D_CHECK(s.lights.size() == size_t(Limits2::kMaxLights));
    s.set_relief(0, nan);  // ignored
    G2D_CHECK(s.shapes[0].relief == 0);
    std::string why;
    G2D_CHECK(validate_scene(s, &why));
    // Data edited directly (not through the builders) is caught by validate_scene.
    Scene2 t = s;
    t.shapes[0].material = 9;
    G2D_CHECK(!validate_scene(t, &why) && !why.empty());
    t = s;
    t.prims[0].a.x = nan;
    G2D_CHECK(!validate_scene(t, &why));
    t = s;
    t.lights.push_back(l);  // one over the limit
    G2D_CHECK(!validate_scene(t, &why));
    // Settings and camera ranges.
    Camera2 cam;
    RenderSettings2 rs;
    G2D_CHECK(validate_settings(rs, cam, &why));
    RenderSettings2 r2 = rs;
    r2.width = Limits2::kMaxImageSize + 1;
    G2D_CHECK(!validate_settings(r2, cam, &why));
    std::printf("  settings error: %s\n", why.c_str());
    r2 = rs;
    r2.rays_per_frame = Limits2::kMaxRaysPerFrame + 1;
    G2D_CHECK(!validate_settings(r2, cam));
    r2 = rs;
    r2.max_bounces = Limits2::kMaxBounces + 1;
    G2D_CHECK(!validate_settings(r2, cam));
    r2 = rs;
    r2.haze = nan;
    G2D_CHECK(!validate_settings(r2, cam));
    r2 = rs;
    r2.exposure_ev = inf;
    G2D_CHECK(!validate_settings(r2, cam));
    Camera2 c2 = cam;
    c2.height_m = 0;
    G2D_CHECK(!validate_settings(rs, c2));
    c2 = cam;
    c2.center = vec2(nan, 0);
    G2D_CHECK(!validate_settings(rs, c2));
    // The CPU reference refuses too (empty image), and renders valid input.
    s.lights.resize(1);
    rs.width = 64;
    rs.height = 36;
    rs.rays_per_frame = 1 << 12;
    G2D_CHECK(render_reference(t, cam, rs).empty());
    G2D_CHECK(render_reference(s, c2, rs).empty());
    G2D_CHECK(render_reference(s, cam, rs).size() == size_t(64) * 36 * 3);
}

int main(int argc, char** argv) { return g2dtest::run_all(argc, argv); }
