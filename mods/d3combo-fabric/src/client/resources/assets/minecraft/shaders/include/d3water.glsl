// D3 Water: the moving water surface. Height above the still surface, in blocks, and its
// horizontal gradient, as a function of the position relative to the camera block.
// The same function runs per vertex (long swell only: a water block has four corners)
// and per pixel (everything, for the shading).
#ifndef D3_WATER_GLSL
#define D3_WATER_GLSL

const float D3_TAU = 6.28318530718;
const float D3_RIPPLE_LIFE = 4.0;
const float D3_RIPPLE_SPEED = 1.7;
const float D3_RIPPLE_WAVELENGTH = 0.85;

// Water vertices carry alpha 253/255 (set by the mod when the chunk is meshed).
bool d3_is_water(float alpha) {
    return abs(alpha * 255.0 - 253.0) < 0.5;
}

// One travelling wave: wavelength in blocks, a whole number of them fits in 1024 blocks
// along each axis, so the pattern is continuous where the camera-relative origin wraps.
void d3_wave(vec2 p, vec2 cycles, float speed, float amp, inout float h, inout vec2 g) {
    vec2 k = cycles * (D3_TAU / 1024.0);
    float ph = dot(k, p) - speed * length(k) * D3Water.x;
    h += amp * sin(ph);
    g += amp * cos(ph) * k;
}

// Long swell: a few crossing wave trains (wavelengths 5..18 blocks).
void d3_swell(vec2 p, inout float h, inout vec2 g) {
    float a = D3Water.y;
    d3_wave(p, vec2(57.0, 23.0), 1.9, a * 1.00, h, g);
    d3_wave(p, vec2(-31.0, 79.0), 1.6, a * 0.75, h, g);
    d3_wave(p, vec2(121.0, -67.0), 1.3, a * 0.50, h, g);
    d3_wave(p, vec2(-97.0, -173.0), 1.1, a * 0.30, h, g);
}

// Wind chop: short waves only the pixels can show (0.7..2 blocks).
void d3_chop(vec2 p, inout float h, inout vec2 g) {
    float a = D3Water.y * 0.22;
    d3_wave(p, vec2(611.0, 233.0), 0.9, a, h, g);
    d3_wave(p, vec2(-389.0, 857.0), 0.8, a * 0.8, h, g);
    d3_wave(p, vec2(1021.0, -701.0), 0.7, a * 0.6, h, g);
}

// Ring ripples from things touching the water. rel = position relative to the camera block.
void d3_ripples(vec2 rel, inout float h, inout vec2 g) {
    int n = int(D3Water.z + 0.5);
    for (int i = 0; i < n && i < D3_MAX_RIPPLES; ++i) {
        vec4 rp = D3Ripples[i];
        float age = rp.z;
        if (age <= 0.0 || age >= D3_RIPPLE_LIFE) continue;
        vec2 d = rel - rp.xy;
        float r = length(d);
        float front = D3_RIPPLE_SPEED * age;
        float x = r - front;
        float width2 = 1.21 + 0.35 * front;
        if (x * x > width2 * 9.0) continue;
        float life = age / D3_RIPPLE_LIFE;
        float env = min(1.0, age * 8.0) * (1.0 - life) * (1.0 - life) / (1.0 + 0.6 * front);
        float packet = exp(-x * x / width2);
        float k = D3_TAU / D3_RIPPLE_WAVELENGTH;
        float amp = rp.w * env * packet * 0.06;
        h += amp * sin(k * x);
        // d/dr of amp * sin(k x): the envelope term is small next to the carrier
        float dh = amp * (k * cos(k * x) - 2.0 * x / width2 * sin(k * x));
        g += dh * (r > 1e-3 ? d / r : vec2(0.0));
    }
}

#endif
