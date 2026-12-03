// d3graphics2d wedge method (RenderSettings2::method = Method::Wedge, the default) against
// the ray method (Method::Rays) on the GPU: same light, no noise, topology splits, robust
// on grazing geometry. Needs a Vulkan device; validation layers must stay clean.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "d3/g2d/demo_scenes.h"
#include "d3/g2d/renderer2d.h"
#include "g2d_test.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

using namespace d3::g2d;

static Renderer2D* g_r = nullptr;

static bool write_png(const char* path, int W, int H, const std::vector<uint8_t>& px) {
    return stbi_write_png(path, W, H, 4, px.data(), W * 4) != 0;
}

static bool render_linear(const Scene2& s, const Camera2& cam, const RenderSettings2& rs, std::vector<float>& lin) {
    g_r->upload(s);
    std::vector<uint8_t> px;
    if (!g_r->render_to_rgba8(cam, rs, px)) return false;
    return g_r->readback_linear(lin);
}

// Relative L1 difference of two linear images after averaging blocks of b x b pixels (the
// ray method is noisy at pixel scale), and the energy ratio b / a.
struct Diff {
    double rel_l1 = 0, energy = 0;
    bool finite = true;
};
static Diff compare(const std::vector<float>& a, const std::vector<float>& b, int W, int H, int blk) {
    Diff d;
    double sa = 0, sb = 0, num = 0;
    for (int by = 0; by + blk <= H; by += blk)
        for (int bx = 0; bx + blk <= W; bx += blk)
            for (int c = 0; c < 3; ++c) {
                double va = 0, vb = 0;
                for (int y = by; y < by + blk; ++y)
                    for (int x = bx; x < bx + blk; ++x) {
                        size_t i = (size_t(y) * W + x) * 3 + c;
                        if (!std::isfinite(a[i]) || !std::isfinite(b[i])) d.finite = false;
                        va += a[i];
                        vb += b[i];
                    }
                sa += va;
                sb += vb;
                num += std::fabs(va - vb);
            }
    d.rel_l1 = sa > 0 ? num / sa : 0;
    d.energy = sa > 0 ? sb / sa : 0;
    return d;
}

static RenderSettings2 settings(int W, int H, Method m) {
    RenderSettings2 rs;
    rs.width = W;
    rs.height = H;
    rs.quality = Quality::Offline;
    rs.method = m;
    rs.rays_per_frame = 1 << 22;  // the ray reference: many rays (the wedge method ignores this)
    rs.max_bounces = 12;
    rs.seed = 3;
    return rs;
}

static int add_mat(Scene2& s, Surf kind, vec3 albedo, float ior = 1.5f, float abbe = 0) {
    Material2 m;
    m.kind = kind;
    m.albedo = albedo;
    m.ior_d = ior;
    m.abbe = abbe;
    return s.add_material(m);
}
static Light2 beam(vec2 pos, vec2 dir, float width, bool spectral = false) {
    Light2 l;
    l.kind = Light2::Beam;
    l.pos = pos;
    l.dir = normalize(dir);
    l.width = width;
    l.spectral = spectral;
    return l;
}

// Energy (haze + bevels) of small scenes, wedge / rays: each part of the light transport.
G2D_TEST(wedge_energy_matches_rays_per_feature) {
    const int W = 320, H = 180;
    Camera2 cam{vec2(0, 0), 8.0f};
    for (int variant = 0; variant < 7; ++variant) {
        Scene2 s;
        const char* name = "";
        if (variant == 0) {
            name = "haze only";
            s.add_light(beam(vec2(-6, 0.3f), vec2(1, 0.1f), 0.4f));
        } else if (variant == 1) {
            name = "absorber";
            int ab = add_mat(s, Surf::Absorber, vec3(0, 0, 0));
            s.add_polygon({Polygon2{{vec2(2, -2), vec2(3, -2), vec2(3, 2), vec2(2, 2)}}}, ab);
            s.add_light(beam(vec2(-6, 0.3f), vec2(1, 0), 0.4f));
        } else if (variant == 2) {
            name = "mirror";
            int mi = add_mat(s, Surf::Mirror, vec3(0.9f, 0.9f, 0.9f));
            s.add_segment(vec2(0.6f, -0.6f), vec2(1.4f, 0.2f), mi);
            s.add_light(beam(vec2(-6, -0.2f), vec2(1, 0), 0.3f));
        } else if (variant == 3) {
            name = "diffuse wall + bevel";
            int df = add_mat(s, Surf::Diffuse, vec3(0.8f, 0.8f, 0.8f));
            s.add_polygon({Polygon2{{vec2(2, -3), vec2(2.5f, -3), vec2(2.5f, 3), vec2(2, 3)}}}, df, 0.2f, 0.2f);
            s.add_light(beam(vec2(-6, 0.2f), vec2(1, 0), 0.4f));
        } else if (variant == 5) {
            name = "relief (metal letters)";
            int me = add_mat(s, Surf::Mirror, vec3(0.9f, 0.9f, 0.9f));
            Material2& mm = s.materials[size_t(me)];
            mm.roughness = 0.22f;
            // Bevel ~7 px wide, like the demo letters at 1080p (a 1-2 px bevel makes the
            // highlight a sub-pixel spike that each renderer samples differently).
            int sh = s.add_polygon({Polygon2{{vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, 1)}}}, me, 0.3f, 0.35f);
            s.set_relief(sh, 30.0f);
            s.add_light(beam(vec2(-6, 0.2f), vec2(1, 0.05f), 0.4f));
        } else if (variant == 6) {
            name = "soft beam, bevelled prism";
            int g = add_mat(s, Surf::Glass, vec3(1, 1, 1), 1.62f, 6.0f);
            s.add_polygon({Polygon2{{vec2(-1.3f, -1.0f), vec2(1.3f, -1.0f), vec2(0, 1.25f)}}}, g, 0.03f, 0.03f);
            Light2 b = beam(vec2(-6, -0.9f), vec2(1, 0.22f), 0.10f, true);
            b.softness = 0.7f;
            b.spread = 0.0015f;
            s.add_light(b);
        } else {
            name = "glass prism (spectral)";
            int g = add_mat(s, Surf::Glass, vec3(1, 1, 1), 1.6f, 11.0f);
            s.add_polygon({Polygon2{{vec2(-1.3f, -1.0f), vec2(1.3f, -1.0f), vec2(0, 1.25f)}}}, g, 0.05f, 0.05f);
            s.add_light(beam(vec2(-6, -0.9f), vec2(1, 0.22f), 0.15f, true));
        }
        s.build();
        std::vector<float> ref, w;
        RenderSettings2 wrs = settings(W, H, Method::Wedge);
        wrs.bounce = Bounce::Beams;  // the same transport as the rays (the glow: bounce_glow_* below)
        G2D_CHECK(render_linear(s, cam, settings(W, H, Method::Rays), ref));
        G2D_CHECK(render_linear(s, cam, wrs, w));
        Diff d = compare(ref, w, W, H, 8);
        std::printf("  %-24s energy wedge/rays %.4f, block L1 %.2f%%\n", name, d.energy, 100 * d.rel_l1);
        G2D_CHECK(d.finite);
        if (variant == 5) {
            // The relief's bevel highlight: the ray method misses part of it (a few pixels of
            // the lit slope come out unshaded; the CPU reference has no highlight at all), so
            // the wedge is checked against the shading formula itself along one row.
            const float k = H / 8.0f;
            const int row = 83;
            const double haze = (w[(size_t(row) * W + 130) * 3] + w[(size_t(row) * W + 130) * 3 + 1] +
                                 w[(size_t(row) * W + 130) * 3 + 2]);  // plain haze before the relief
            float dx = 1.0f, dy = 0.05f, dl = std::sqrt(dx * dx + dy * dy);
            dx /= dl, dy /= dl;
            float L[3] = {-dx * 0.894427f, -dy * 0.894427f, 0.447214f};
            float ll = std::sqrt(L[0] * L[0] + L[1] * L[1] + L[2] * L[2]);
            for (float& c : L) c /= ll;
            float Hh[3] = {L[0], L[1], L[2] + 1.0f};
            float hl = std::sqrt(Hh[0] * Hh[0] + Hh[1] * Hh[1] + Hh[2] * Hh[2]);
            for (float& c : Hh) c /= hl;
            const float e = 2.0f / (0.22f * 0.22f + 0.004f), gain = 30.0f * 0.9f;
            int bad = 0;
            for (int x = 138; x <= 142; ++x) {  // the bevel (the beam profile drifts further on)
                float s_in = (x + 0.5f - W / 2) / k + 1.0f;  // depth into the relief (m)
                float N[3] = {0, 0, 1};
                if (s_in < 0.3f) {
                    float q = 1.0f - s_in / 0.3f, slope = (0.35f / 0.3f) * q / std::sqrt(std::fmax(1 - q * q, 1e-4f));
                    float nl = std::sqrt(slope * slope + 1);
                    N[0] = -slope / nl, N[2] = 1 / nl;
                }
                float ndh = std::fmax(0.0f, N[0] * Hh[0] + N[1] * Hh[1] + N[2] * Hh[2]);
                float diff = std::fmax(0.0f, N[0] * L[0] + N[1] * L[1] + N[2] * L[2]);
                double want = haze * gain * (0.5f * diff + std::pow(ndh, e) * (e + 2) * 0.125f);
                size_t i = (size_t(row) * W + x) * 3;
                double got = w[i] + w[i + 1] + w[i + 2];
                if (std::fabs(got - want) > 0.10 * want + 0.5) {
                    std::printf("    relief px %d: wedge %.1f, formula %.1f, rays %.1f\n", x, got, want,
                                ref[i] + ref[i + 1] + ref[i + 2]);
                    ++bad;
                }
            }
            G2D_CHECK(bad == 0);
            continue;
        }
        G2D_NEAR(d.energy, 1.0, 0.03);
        G2D_CHECK(d.rel_l1 < 0.12);
    }
}

// The demo scenes (prism, mirror) against a high-ray-count ray render: same picture.
G2D_TEST(wedge_matches_ray_reference) {
    const int W = 480, H = 270;
    for (const char* name : {"prism", "mirror"}) {
        DemoScene ds;
        if (!build_demo_scene(name, 3.0f, ds)) {
            std::printf("  %s: font missing, skipped\n", name);
            continue;
        }
        RenderSettings2 ref_rs = settings(W, H, Method::Rays), w_rs = settings(W, H, Method::Wedge);
        for (RenderSettings2* rs : {&ref_rs, &w_rs}) {
            rs->haze = ds.haze;
            rs->surface_gain = ds.surface_gain;
            rs->ambient = ds.ambient;
        }
        std::vector<float> ref, w;
        G2D_CHECK(render_linear(ds.scene, ds.camera, ref_rs, ref));
        G2D_CHECK(render_linear(ds.scene, ds.camera, w_rs, w));
        Diff d = compare(ref, w, W, H, 6);
        std::printf("  %-6s energy wedge/rays %.4f, block L1 %.2f%%\n", name, d.energy, 100 * d.rel_l1);
        G2D_CHECK(d.finite);
        G2D_NEAR(d.energy, 1.0, 0.03);
        G2D_CHECK(d.rel_l1 < 0.10);
    }
}

// A beam whose upper half hits a 45 degree mirror: the wedge between a reflected and a
// passing ray must not be drawn (it would smear light across the gap behind the mirror);
// the interval is split where the topology changes.
G2D_TEST(wedge_split_on_topology_change) {
    const int W = 320, H = 180;
    const float k = H / 8.0f;  // px per m
    Scene2 s;
    int mi = add_mat(s, Surf::Mirror, vec3(1, 1, 1));
    int ab = add_mat(s, Surf::Absorber, vec3(0, 0, 0));
    // Mirror from (0, 0) to (1, 1): catches the beam rows y in (0, 0.5], reflects them up.
    s.add_segment(vec2(0.0f, 0.0f), vec2(1.0f, 1.0f), mi, 0.0f);
    s.add_polygon({Polygon2{{vec2(5, -3), vec2(6, -3), vec2(6, 3), vec2(5, 3)}}}, ab);  // stops the rest
    Light2 l = beam(vec2(-6, 0.0f), vec2(1, 0), 1.0f);  // rows y in [-0.5, 0.5]
    s.add_light(l);
    s.build();
    Camera2 cam{vec2(0, 0), 8.0f};
    RenderSettings2 rs = settings(W, H, Method::Wedge);
    rs.quality = Quality::Realtime;
    std::vector<float> img;
    G2D_CHECK(render_linear(s, cam, rs, img));
    auto ws = g_r->wedge_stats();
    std::printf("  base pairs %u, rays traced %u, wedges %u\n", ws.pairs, ws.traces, ws.drawn);
    G2D_CHECK(ws.traces > ws.pairs + 2);  // refinement traced extra rays at the split
    // Luminance in a world-space box.
    auto box = [&](float x0, float x1, float y0, float y1) {
        double sum = 0;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                float wx = (x + 0.5f) / k - 0.5f * W / k, wy = 4.0f - (y + 0.5f) / k;
                if (wx < x0 || wx > x1 || wy < y0 || wy > y1) continue;
                const float* p = &img[(size_t(y) * W + x) * 3];
                sum += p[0] + p[1] + p[2];
            }
        return sum;
    };
    double lower = box(2.5f, 4.5f, -0.4f, -0.1f);  // the half that passes: lit
    double shadow = box(2.5f, 4.5f, 0.15f, 0.4f);  // behind the mirror: dark
    double up = box(0.1f, 0.9f, 1.6f, 3.5f);        // the reflected half going up: lit
    std::printf("  passing %.2f, behind the mirror %.4f, reflected %.2f\n", lower, shadow, up);
    G2D_CHECK(lower > 0 && up > 0);
    G2D_CHECK(shadow < 0.01 * lower);
}

// Rays exactly along an edge, through vertices and tangent to a circle: finite, no light
// leaking out of a closed absorbing box, no hang.
G2D_TEST(no_nan_on_grazing_wedge) {
    Scene2 s;
    int ab = add_mat(s, Surf::Absorber, vec3(0, 0, 0));
    int g = add_mat(s, Surf::Glass, vec3(1, 1, 1), 1.5f, 20.0f);
    int mi = add_mat(s, Surf::Mirror, vec3(1, 1, 1));
    s.add_polygon({Polygon2{{vec2(-3, -3), vec2(3, -3), vec2(3, 3), vec2(-3, 3)}}}, ab);
    s.add_polygon({Polygon2{{vec2(0, 0), vec2(1, 0), vec2(1, 1), vec2(0, 1)}}}, g, 0.05f, 0.05f);
    s.add_circle(vec2(-1.5f, 1.5f), 0.5f, mi, 0.2f, 0.2f);
    // A beam whose rays run exactly along the square's bottom edge (y = 0) and its top edge.
    Light2 b = beam(vec2(-2.5f, 0.5f), vec2(1, 0), 1.0f, true);
    s.add_light(b);
    // A beam tangent to the mirror ball (y = 2.0 touches its top).
    Light2 t = beam(vec2(-2.9f, 1.75f), vec2(1, 0), 0.5f);
    s.add_light(t);
    // A point light on the diagonal through the square's corners, and one inside it.
    Light2 p;
    p.kind = Light2::Point;
    p.pos = vec2(-1, -1);
    s.add_light(p);
    p.pos = vec2(0.5f, 0.5f);
    p.spectral = true;
    s.add_light(p);
    s.build();
    Camera2 cam{vec2(0, 0), 8.0f};
    const int W = 320, H = 180;
    const float k = H / 8.0f;
    for (Quality q : {Quality::Realtime, Quality::Offline}) {
        RenderSettings2 rs = settings(W, H, Method::Wedge);
        rs.quality = q;
        rs.max_bounces = 32;
        std::vector<float> img;
        G2D_CHECK(render_linear(s, cam, rs, img));
        bool finite = true;
        double inside = 0, outside = 0;
        // The filter footprint (output px): the 1 px tent, plus in Realtime the bilinear
        // upsampling of the half-resolution light.
        const float margin = (q == Quality::Realtime ? 5.0f : 2.5f) / k;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const float* px = &img[(size_t(y) * W + x) * 3];
                for (int c = 0; c < 3; ++c) finite &= std::isfinite(px[c]);
                float wx = (x + 0.5f - W / 2) / k, wy = (H / 2 - y - 0.5f) / k;
                bool out = std::fabs(wx) > 3.0f + margin || std::fabs(wy) > 3.0f + margin;
                (out ? outside : inside) += px[0] + px[1] + px[2];
            }
        std::printf("  %s: inside %.1f, leaked outside %.6f\n", q == Quality::Realtime ? "realtime" : "offline", inside,
                    outside);
        auto ws = g_r->wedge_stats();
        std::printf("    pairs %u, rays %u, wedges %u (wanted %u), unresolved %u\n", ws.pairs, ws.traces, ws.drawn, ws.wanted,
                    ws.unresolved);
        G2D_CHECK(finite);
        G2D_CHECK(inside > 0);
        G2D_CHECK(outside <= 1e-9 * inside);  // float rounding of the analytic filter only
    }
}

// The same seed gives the same image bit for bit (wedges are written and blended in a fixed
// order), also with refinement rounds and several lights.
G2D_TEST(wedge_same_seed_same_image) {
    DemoScene ds;
    if (!build_demo_scene("kinex", 3.0f, ds)) return;
    RenderSettings2 rs = settings(480, 270, Method::Wedge);
    rs.quality = Quality::Realtime;
    std::vector<uint8_t> a, b;
    g_r->upload(ds.scene);
    G2D_CHECK(g_r->render_to_rgba8(ds.camera, rs, a));
    g_r->upload(ds.scene);
    G2D_CHECK(g_r->render_to_rgba8(ds.camera, rs, b));
    G2D_CHECK(a == b);
    auto ws = g_r->wedge_stats();
    std::printf("  %u wedges, %u rays\n", ws.drawn, ws.traces);
    G2D_CHECK(ws.traces > ws.pairs);  // refinement rounds ran
}

// Bounce::Glow against the CPU reference. A narrow beam falls straight down onto a diffuse
// floor; in the reference an absorbing half ring of radius R around the hit stops every
// bounced ray after exactly R, which is the light the glow stands for (a Lambertian bounce
// whose rays travel R). Energy of the bounce = image(diffuse floor) - image(absorbing floor),
// with bevel glints off (surface_gain 0). Also: the glow stays a pool (no light beyond 2.5 R
// apart from the beam itself), and it costs no extra wedges.
static double total(const std::vector<float>& img) {
    double s = 0;
    for (float v : img) s += v;
    return s;
}
static Scene2 floor_scene(Surf floor_kind, float R, bool ring) {
    Scene2 s;
    int fl = add_mat(s, floor_kind, vec3(0.7f, 0.7f, 0.7f));
    s.add_polygon({Polygon2{{vec2(-12, -1.6f), vec2(12, -1.6f), vec2(12, -1), vec2(-12, -1)}}}, fl);
    if (ring) {
        int ab = add_mat(s, Surf::Absorber, vec3(0, 0, 0));
        Polygon2 p;  // half ring, R .. R + 0.2, a little below the floor top at both ends
        const int n = 128;
        for (int i = 0; i <= n; ++i) {
            float a = -0.05f + (3.14159265f + 0.1f) * i / n;
            p.pts.push_back(vec2(std::cos(a) * (R + 0.2f), -1 + std::sin(a) * (R + 0.2f)));
        }
        for (int i = n; i >= 0; --i) {
            float a = -0.05f + (3.14159265f + 0.1f) * i / n;
            p.pts.push_back(vec2(std::cos(a) * R, -1 + std::sin(a) * R));
        }
        s.add_polygon({p}, ab);
    }
    s.add_light(beam(vec2(0, -1 + 0.8f * R), vec2(0, -1), 0.08f));
    s.build();
    return s;
}

G2D_TEST(bounce_glow_energy_matches_cpu_reference) {
    const int W = 320, H = 180;
    const float R = 1.0f;
    Camera2 cam{vec2(0, 0), 8.0f};
    RenderSettings2 rs = settings(W, H, Method::Wedge);
    rs.quality = Quality::Realtime;
    rs.surface_gain = 0;
    rs.bounce_radius = R;
    RenderSettings2 ref_rs = settings(W, H, Method::Rays);
    ref_rs.surface_gain = 0;
    ref_rs.rays_per_frame = 1 << 20;
    std::vector<float> glow, absorb;
    G2D_CHECK(render_linear(floor_scene(Surf::Diffuse, R, false), cam, rs, glow));
    const uint32_t wedges_glow = g_r->wedge_stats().drawn;
    G2D_CHECK(render_linear(floor_scene(Surf::Absorber, R, false), cam, rs, absorb));
    const uint32_t wedges_absorb = g_r->wedge_stats().drawn;
    const std::vector<float> ref = render_reference(floor_scene(Surf::Diffuse, R, true), cam, ref_rs);
    const std::vector<float> ref_ab = render_reference(floor_scene(Surf::Absorber, R, true), cam, ref_rs);
    G2D_CHECK(!ref.empty() && !ref_ab.empty());
    const double e_glow = total(glow) - total(absorb), e_ref = total(ref) - total(ref_ab);
    const double beam = total(absorb);
    // Analytic: albedo x R / (beam length) of the direct beam's haze light.
    const double e_formula = 0.7 * R / (0.8 * R) * beam;
    std::printf("  beam %.1f, bounce: glow %.2f, CPU reference %.2f, formula %.2f (glow/ref %.4f)\n", beam, e_glow,
                e_ref, e_formula, e_ref > 0 ? e_glow / e_ref : 0.0);
    G2D_NEAR(e_glow / e_ref, 1.0, 0.05);
    G2D_NEAR(e_glow / e_formula, 1.0, 0.03);
    // A pool: nearly all of the bounce within 2.5 R of the hit (outside the beam column).
    const float k = H / 8.0f;
    double far = 0;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            float wx = (x + 0.5f - W / 2) / k, wy = (H / 2 - y - 0.5f) / k;
            if (std::fabs(wx) < 0.3f) continue;  // the beam
            if (std::hypot(wx, wy + 1) > 2.5f * R) {
                size_t i = (size_t(y) * W + x) * 3;
                far += glow[i] + glow[i + 1] + glow[i + 2] - absorb[i] - absorb[i + 1] - absorb[i + 2];
            }
        }
    std::printf("  beyond 2.5 R: %.3f%% of the bounce; wedges %u (absorbing floor %u)\n", 100 * far / e_glow,
                wedges_glow, wedges_absorb);
    G2D_CHECK(far < 0.01 * e_glow);
    G2D_CHECK(wedges_glow <= wedges_absorb + 4);  // the bounce is not drawn as beams
}

// The look, for a person: the beam-and-floor scene with the glow and with the old fan of
// beams (build-2d/shots/bounce_glow.png, bounce_beams.png).
G2D_TEST(bounce_glow_screenshot) {
    Scene2 s;
    int fl = add_mat(s, Surf::Diffuse, vec3(0.7f, 0.7f, 0.7f));
    int bx = add_mat(s, Surf::Diffuse, vec3(0.9f, 0.5f, 0.2f));
    s.add_polygon({Polygon2{{vec2(-9, -3.6f), vec2(9, -3.6f), vec2(9, -3), vec2(-9, -3)}}}, fl);
    s.add_polygon({Polygon2{{vec2(3, -3), vec2(4.2f, -3), vec2(4.2f, -1.8f), vec2(3, -1.8f)}}}, bx);
    s.add_light(beam(vec2(-6, 3), vec2(0.6f, -1), 0.15f));
    s.add_light(beam(vec2(0, 3.5f), vec2(0.62f, -1), 0.1f));
    s.build();
    Camera2 cam{vec2(0, 0), 8.0f};
    for (int mode = 0; mode < 2; ++mode) {
        RenderSettings2 rs = settings(960, 540, Method::Wedge);
        rs.quality = Quality::Realtime;
        rs.ambient = 0.05f;
        rs.haze = 0.6f;
        rs.bounce = mode == 0 ? Bounce::Glow : Bounce::Beams;
        g_r->upload(s);
        std::vector<uint8_t> px;
        G2D_CHECK(g_r->render_to_rgba8(cam, rs, px));
        const char* path = mode == 0 ? "shots/bounce_glow.png" : "shots/bounce_beams.png";
        if (write_png(path, 960, 540, px)) std::printf("  wrote %s\n", path);
    }
}

int main(int argc, char** argv) {
    d3::gfx::Context ctx;
    d3::gfx::ContextDesc cd;
    cd.needSwapchain = false;
    cd.validation = std::getenv("D3_NO_VALIDATION") == nullptr;
    if (!ctx.init(cd) || !ctx.selectQueue(VK_NULL_HANDLE)) {
        std::printf("no Vulkan device: GPU tests skipped\n");
        return 0;
    }
    Renderer2D r;
    r.init(ctx);
    g_r = &r;
    int rc = g2dtest::run_all(argc, argv);
    r.shutdown();
    ctx.shutdown();
    uint32_t errs = d3::gfx::validationErrorCount(), warns = d3::gfx::validationWarningCount();
    std::printf("validation: %u errors, %u warnings\n", errs, warns);
    if (errs) rc = 1;
    return rc;
}
