// Small built-in 2D light scenes for demos, benchmarks and smoke tests.
#pragma once

#include <string>
#include <vector>

#include "d3/g2d/optics.h"

namespace d3::g2d {

struct DemoScene {
    Scene2 scene;
    Camera2 camera;
    float exposure_ev = 0;  // includes the fade-in of splash scenes
    float haze = 1;
    float ambient = 0.03f;
    float surface_gain = 1;
    float glow = 0;
    // Afterglow of a clip: fraction of the previous frame's light kept per 1/120 s (0 = none).
    // Applied by the frame sequencer (light fades over a few frames instead of vanishing).
    float afterglow = 0;
};

// Splash layout of the "KINEX" word: centred, 60% of the 16 m frame width, centre 47% from
// the top (camera: 9 m tall, centred on the origin).
constexpr float kSplashWordWidth = 9.6f, kSplashWordCenterY = 0.27f;

// Names: "prism", "mirror", "glass", "oled", "crimson" (2.5 s splash clips with the KINEX word, need a font;
// see text.h) and "kinex" (lighting test of the word). time_s
// animates the lights (continuous in t: same seed every frame, no shimmer). Returns false
// for an unknown name or a missing font.
bool build_demo_scene(const std::string& name, float time_s, DemoScene& out, const std::string& font_path = "");
std::vector<std::string> demo_scene_names();

}  // namespace d3::g2d
