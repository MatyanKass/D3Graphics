// Small built-in 2D light scenes for demos, benchmarks and smoke tests.
#pragma once

#include <string>
#include <vector>

#include "d3/g2d/optics.h"

namespace d3::g2d {

struct DemoScene {
    Scene2 scene;
    Camera2 camera;
    float exposure_ev = 0;
    float haze = 1;
};

// Names: "prism", "mirror", "glass", "kinex" (needs a font; see text.h). time_s animates
// the moving lights. Returns false for an unknown name.
bool build_demo_scene(const std::string& name, float time_s, DemoScene& out, const std::string& font_path = "");
std::vector<std::string> demo_scene_names();

}  // namespace d3::g2d
