// D3 Water: the moving water surface. Height above the still surface, in blocks, and its
// horizontal gradient, as a function of the position relative to the camera block.
// The same functions run per vertex (long swell only: a water block has four corners)
// and per pixel (everything, for the shading).
//
// Shared by two paths: the vanilla translucent chunk shader (#moj_import <d3water.glsl>)
// and Embeddium's chunk shader (the mod inserts this file into it). The uniform values
// are written by dev.d3.combo.client.WaterUniforms; keep the names in step with it.
#ifndef D3_WATER_GLSL
#define D3_WATER_GLSL

#define D3_MAX_RIPPLES 24

uniform vec4 D3Water;       // x time (s), y swell height (blocks), z ripple count, w shading (0 = off)
uniform vec4 D3CameraMod;   // camera block position modulo 1024
uniform vec4 D3CamFrac;     // camera position minus the camera block (0..1)
// 24 ripples, four per matrix, one per column: x, z relative to the camera block; age (s); strength
uniform mat4 D3Rip0;
uniform mat4 D3Rip1;
uniform mat4 D3Rip2;
uniform mat4 D3Rip3;
uniform mat4 D3Rip4;
uniform mat4 D3Rip5;

const float D3_TAU = 6.28318530718;
const float D3_RIPPLE_LIFE = 4.0;
const float D3_RIPPLE_SPEED = 1.7;
const float D3_RIPPLE_WAVELENGTH = 0.85;

// Vanilla path: water vertices carry alpha 253/255 (set by the mod when the chunk is meshed).
bool d3_is_water(float alpha) {
    return abs(alpha * 255.0 - 253.0) < 0.5;
}

vec4 d3_ripple(int i) {
    if (i < 4) return D3Rip0[i];
    if (i < 8) return D3Rip1[i - 4];
    if (i < 12) return D3Rip2[i - 8];
    if (i < 16) return D3Rip3[i - 12];
    if (i < 20) return D3Rip4[i - 16];
    return D3Rip5[i - 20];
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
        vec4 rp = d3_ripple(i);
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

// Vertical offset of a surface vertex. rel: relative to the camera block; f: fract of the
// vertex height inside its block (the still surface sits at 0.3..1).
float d3_vertex_offset(vec3 rel, float f) {
    float h = 0.0;
    vec2 g = vec2(0.0);
    d3_swell(rel.xz + D3CameraMod.xz, h, g);
    // fade the motion out in shallow flowing water and far away
    float far = clamp(1.0 - (length(rel.xz) - 96.0) / 32.0, 0.0, 1.0);
    return h * far * smoothstep(0.3, 0.8, f);
}

// Per-pixel light on the moving surface (slopes facing the sky brighten, slopes facing
// away darken, crests glint). base: the lit vertex colour, so it follows day, night, caves.
vec4 d3_shade(vec4 color, vec3 rel, vec3 base) {
    float dist = length(rel.xz);
    float h = 0.0;
    vec2 g = vec2(0.0);
    vec2 p = rel.xz + D3CameraMod.xz;
    d3_swell(p, h, g);
    // short waves and rings alias into noise far away: fade them with distance
    float nearK = clamp(1.0 - (dist - 24.0) / 24.0, 0.0, 1.0);
    if (nearK > 0.0) {
        float h2 = 0.0;
        vec2 g2 = vec2(0.0);
        d3_chop(p, h2, g2);
        d3_ripples(rel.xz, h2, g2);
        g += g2 * nearK;
    }
    vec3 n = normalize(vec3(-g.x, 1.0, -g.y));
    vec3 toEye = normalize(D3CamFrac.xyz - rel);
    // sky light from above and slightly from one side; a tight glint on steep crests
    const vec3 light = vec3(0.38, 0.86, 0.34);
    float diff = dot(n, light) - light.y;                 // 0 on flat water
    float fres = pow(1.0 - clamp(dot(n, toEye), 0.0, 1.0), 4.0);
    float spec = pow(clamp(dot(n, normalize(light + toEye)), 0.0, 1.0), 180.0);
    float k = D3Water.w;
    float lum = dot(base, vec3(0.3333));
    color.rgb *= 1.0 + k * (2.2 * diff + 0.35 * (fres - 0.05));
    color.rgb += k * spec * 0.9 * lum;
    color.a = clamp(color.a + k * (0.25 * fres + spec), 0.0, 1.0);
    return color;
}

#endif
