// Text outlines with stb_truetype (fetched at a pinned commit, see CMakeLists.txt).
#include "d3/g2d/text.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4505 4996 4244 4100 4127 4189)
#endif
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#ifdef _MSC_VER
#pragma warning(pop)
#endif

namespace d3::g2d {

namespace {

std::vector<unsigned char> read_file(const std::string& path) {
    std::vector<unsigned char> data;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return data;
    std::fseek(f, 0, SEEK_END);
    long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    if (n > 0 && n < (64 << 20)) {
        data.resize(size_t(n));
        if (std::fread(data.data(), 1, data.size(), f) != data.size()) data.clear();
    }
    std::fclose(f);
    return data;
}

std::vector<uint32_t> decode_utf8(const std::string& s) {
    std::vector<uint32_t> out;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = (unsigned char)s[i];
        uint32_t cp;
        int n;
        if (c < 0x80) cp = c, n = 1;
        else if ((c >> 5) == 6) cp = c & 0x1F, n = 2;
        else if ((c >> 4) == 14) cp = c & 0x0F, n = 3;
        else if ((c >> 3) == 30) cp = c & 0x07, n = 4;
        else {
            ++i;
            continue;
        }
        if (i + n > s.size()) break;
        for (int k = 1; k < n; ++k) cp = (cp << 6) | ((unsigned char)s[i + k] & 0x3F);
        out.push_back(cp);
        i += n;
    }
    return out;
}

bool point_in(const Polygon2& p, vec2 q) {
    bool in = false;
    size_t n = p.pts.size();
    for (size_t i = 0, j = n - 1; i < n; j = i++) {
        vec2 a = p.pts[i], b = p.pts[j];
        if ((a.y > q.y) != (b.y > q.y) && q.x < a.x + (q.y - a.y) / (b.y - a.y) * (b.x - a.x)) in = !in;
    }
    return in;
}

void clean(Polygon2& p, float eps) {
    std::vector<vec2> out;
    for (vec2 v : p.pts)
        if (out.empty() || length(v - out.back()) > eps) out.push_back(v);
    while (out.size() > 1 && length(out.front() - out.back()) <= eps) out.pop_back();
    // Drop collinear points.
    bool changed = true;
    while (changed && out.size() > 3) {
        changed = false;
        for (size_t i = 0; i < out.size() && out.size() > 3; ++i) {
            vec2 a = out[(i + out.size() - 1) % out.size()], b = out[i], c = out[(i + 1) % out.size()];
            if (std::fabs(cross(b - a, c - b)) < eps * eps * 0.01f && dot(b - a, c - b) > 0) {
                out.erase(out.begin() + long(i));
                changed = true;
            }
        }
    }
    p.pts = std::move(out);
}

}  // namespace

std::vector<Polygon2> text_to_polygons(const std::string& utf8, const std::string& font_path, float height_m,
                                       float flatness) {
    std::vector<Polygon2> result;
    std::vector<unsigned char> data = read_file(font_path);
    if (data.empty()) return result;
    stbtt_fontinfo font;
    int off = stbtt_GetFontOffsetForIndex(data.data(), 0);
    if (off < 0 || !stbtt_InitFont(&font, data.data(), off)) return result;
    int x0, y0, x1, y1;
    float cap = 0;
    if (stbtt_GetCodepointBox(&font, 'H', &x0, &y0, &x1, &y1)) cap = float(y1);
    if (cap <= 0) {
        int asc, desc, gap;
        stbtt_GetFontVMetrics(&font, &asc, &desc, &gap);
        cap = float(asc) * 0.7f;
    }
    const float scale = height_m / cap;
    flatness = std::fmax(flatness, 1e-6f);
    float pen = 0;
    std::vector<uint32_t> cps = decode_utf8(utf8);
    for (size_t ci = 0; ci < cps.size(); ++ci) {
        uint32_t cp = cps[ci];
        int adv, lsb;
        stbtt_GetCodepointHMetrics(&font, int(cp), &adv, &lsb);
        stbtt_vertex* v = nullptr;
        int nv = stbtt_GetCodepointShape(&font, int(cp), &v);
        std::vector<Polygon2> glyph;
        Polygon2 cur;
        vec2 last(0, 0);
        auto P = [&](float x, float y) { return vec2(pen + x * scale, y * scale); };
        for (int i = 0; i < nv; ++i) {
            const stbtt_vertex& e = v[i];
            vec2 to = P(e.x, e.y);
            if (e.type == STBTT_vmove) {
                if (cur.pts.size() >= 3) glyph.push_back(cur);
                cur.pts.clear();
                cur.pts.push_back(to);
            } else if (e.type == STBTT_vline) {
                cur.pts.push_back(to);
            } else if (e.type == STBTT_vcurve) {
                vec2 c = P(e.cx, e.cy);
                float dev = length(last - c * 2.0f + to) * 0.25f;
                int n = std::clamp(int(std::ceil(std::sqrt(dev / flatness))), 1, 64);
                for (int k = 1; k <= n; ++k) {
                    float t = float(k) / n, u = 1 - t;
                    cur.pts.push_back(last * (u * u) + c * (2 * u * t) + to * (t * t));
                }
            } else if (e.type == STBTT_vcubic) {
                vec2 c1 = P(e.cx, e.cy), c2 = P(e.cx1, e.cy1);
                float dev = std::fmax(length(last - c1 * 2.0f + c2), length(c1 - c2 * 2.0f + to)) * 0.75f;
                int n = std::clamp(int(std::ceil(std::sqrt(dev / flatness))), 1, 64);
                for (int k = 1; k <= n; ++k) {
                    float t = float(k) / n, u = 1 - t;
                    cur.pts.push_back(last * (u * u * u) + c1 * (3 * u * u * t) + c2 * (3 * u * t * t) + to * (t * t * t));
                }
            }
            last = to;
        }
        if (cur.pts.size() >= 3) glyph.push_back(cur);
        if (v) stbtt_FreeShape(&font, v);
        for (auto& g : glyph) clean(g, height_m * 1e-5f);
        glyph.erase(std::remove_if(glyph.begin(), glyph.end(), [](const Polygon2& g) { return g.pts.size() < 3; }),
                    glyph.end());
        // Orientation from nesting depth: even depth = solid (CCW), odd = hole (CW).
        for (size_t a = 0; a < glyph.size(); ++a) {
            int depth = 0;
            for (size_t b = 0; b < glyph.size(); ++b)
                if (a != b && point_in(glyph[b], glyph[a].pts[0])) ++depth;
            bool want_ccw = depth % 2 == 0;
            if ((signed_area(glyph[a]) > 0) != want_ccw) std::reverse(glyph[a].pts.begin(), glyph[a].pts.end());
        }
        for (auto& g : glyph) result.push_back(std::move(g));
        pen += float(adv) * scale;
        if (ci + 1 < cps.size()) pen += float(stbtt_GetCodepointKernAdvance(&font, int(cp), int(cps[ci + 1]))) * scale;
    }
    return result;
}

bool polygons_bounds(const std::vector<Polygon2>& polys, vec2& bmin, vec2& bmax) {
    bmin = vec2(1e30f, 1e30f);
    bmax = vec2(-1e30f, -1e30f);
    bool any = false;
    for (auto& p : polys)
        for (vec2 v : p.pts) {
            bmin = vec2(std::fmin(bmin.x, v.x), std::fmin(bmin.y, v.y));
            bmax = vec2(std::fmax(bmax.x, v.x), std::fmax(bmax.y, v.y));
            any = true;
        }
    return any;
}

void translate_polygons(std::vector<Polygon2>& polys, vec2 offset) {
    for (auto& p : polys)
        for (vec2& v : p.pts) v = v + offset;
}

}  // namespace d3::g2d
