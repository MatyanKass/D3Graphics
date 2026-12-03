// d3graphics2d: text as 2D geometry (stb_truetype outlines -> polygons).
#pragma once

#include <string>
#include <vector>

#include "d3/g2d/optics.h"

namespace d3::g2d {

// Outlines of a UTF-8 string. height_m is the cap height (the height of "H"); the text
// starts at x = 0 on the baseline y = 0 (Y up). Bezier curves are flattened so that no
// point is further than `flatness` metres from the curve. Solid contours are
// counter-clockwise, holes (inside "O", "A", ...) clockwise, ready for Scene2::add_polygon.
// Returns empty on a missing/broken font.
std::vector<Polygon2> text_to_polygons(const std::string& utf8, const std::string& font_path, float height_m,
                                       float flatness);

bool polygons_bounds(const std::vector<Polygon2>& polys, vec2& bmin, vec2& bmax);
void translate_polygons(std::vector<Polygon2>& polys, vec2 offset);

}  // namespace d3::g2d
