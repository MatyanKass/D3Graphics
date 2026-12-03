// d3graphics2d text outlines (stb_truetype): contours, orientation, size, simplicity.
#include <cmath>
#include <cstdio>

#include "d3/g2d/text.h"
#include "g2d_test.h"

using namespace d3::g2d;

static const char* font() {
    static const char* cands[] = {"C:/Windows/Fonts/seguibl.ttf", "C:/Windows/Fonts/arialbd.ttf",
                                  "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"};
    for (const char* c : cands)
        if (FILE* f = std::fopen(c, "rb")) {
            std::fclose(f);
            return c;
        }
    return nullptr;
}

static bool seg_cross(vec2 a, vec2 b, vec2 c, vec2 d) {
    float d1 = cross(b - a, c - a), d2 = cross(b - a, d - a), d3 = cross(d - c, a - c), d4 = cross(d - c, b - c);
    return ((d1 > 0 && d2 < 0) || (d1 < 0 && d2 > 0)) && ((d3 > 0 && d4 < 0) || (d3 < 0 && d4 > 0));
}

G2D_TEST(text_O_has_hole_with_opposite_winding) {
    const char* f = font();
    G2D_CHECK(f != nullptr);
    if (!f) return;
    auto polys = text_to_polygons("O", f, 1.0f, 0.002f);
    G2D_CHECK(polys.size() == 2);
    if (polys.size() != 2) return;
    float a0 = signed_area(polys[0]), a1 = signed_area(polys[1]);
    G2D_CHECK(a0 * a1 < 0);                       // opposite orientation
    G2D_CHECK(std::fmax(a0, a1) > 0);             // the outer one is counter-clockwise
    G2D_CHECK(std::fabs(std::fmax(a0, a1)) > std::fabs(std::fmin(a0, a1)));  // outer is bigger
}

G2D_TEST(text_KINEX_width_and_height) {
    const char* f = font();
    if (!f) return;
    auto polys = text_to_polygons("KINEX", f, 1.0f, 0.002f);
    vec2 mn, mx;
    G2D_CHECK(polygons_bounds(polys, mn, mx));
    std::printf("  KINEX: %zu contours, width %.3f, height %.3f\n", polys.size(), mx.x - mn.x, mx.y - mn.y);
    G2D_CHECK(mx.x - mn.x > 2.5f);
    G2D_NEAR(mx.y - mn.y, 1.0, 0.03);  // height_m = cap height
    G2D_NEAR(mn.y, 0.0, 0.03);         // sits on the baseline
    G2D_CHECK(polys.size() == 5);      // K, I, N, E, X: no holes
    for (auto& p : polys) G2D_CHECK(signed_area(p) > 0);
}

G2D_TEST(text_K_no_self_intersections) {
    const char* f = font();
    if (!f) return;
    auto polys = text_to_polygons("K", f, 1.0f, 0.001f);
    G2D_CHECK(!polys.empty());
    int bad = 0;
    std::vector<std::pair<vec2, vec2>> edges;
    for (auto& p : polys)
        for (size_t i = 0; i < p.pts.size(); ++i) edges.push_back({p.pts[i], p.pts[(i + 1) % p.pts.size()]});
    for (size_t i = 0; i < edges.size(); ++i)
        for (size_t j = i + 1; j < edges.size(); ++j)
            if (seg_cross(edges[i].first, edges[i].second, edges[j].first, edges[j].second)) ++bad;
    G2D_CHECK(bad == 0);
}

G2D_TEST(text_flatness_controls_detail) {
    const char* f = font();
    if (!f) return;
    auto coarse = text_to_polygons("O", f, 1.0f, 0.02f), fine = text_to_polygons("O", f, 1.0f, 0.0005f);
    size_t nc = 0, nf = 0;
    for (auto& p : coarse) nc += p.pts.size();
    for (auto& p : fine) nf += p.pts.size();
    G2D_CHECK(nf > nc * 2);
    G2D_CHECK(text_to_polygons("A", "no_such_font.ttf", 1.0f, 0.01f).empty());  // missing font: empty, no crash
    G2D_CHECK(text_to_polygons("", f, 1.0f, 0.01f).empty());
}

int main(int argc, char** argv) { return g2dtest::run_all(argc, argv); }
