// Physical sky, same model as d3core/include/d3/core/atmosphere.h.
#ifndef D3_ATMOSPHERE_GLSL
#define D3_ATMOSPHERE_GLSL
#include "common.glsl"

layout(set = 0, binding = 6) uniform sampler2D uMultiScatter;  // 32x32, u = mu_s, v = h

bool raySphere(vec3 o, vec3 d, float r, out float t0, out float t1) {
    float b = dot(o, d);
    float c = dot(o, o) - r * r;
    float disc = b * b - c;
    t0 = 0.0; t1 = 0.0;
    if (disc < 0.0) return false;
    float s = sqrt(disc);
    t0 = -b - s;
    t1 = -b + s;
    return true;
}

vec3 atmoExtinction(float h) {
    float r = exp(-h / F.atmo0.z);
    float m = exp(-h / F.atmo0.w);
    float oz = max(0.0, 1.0 - abs(h - F.atmoOzone.w) / F.atmo1.x);
    return F.atmoRayleigh.rgb * r + vec3(F.atmoMie.y * F.atmoMie.z * m) + F.atmoOzone.rgb * oz;
}

vec3 atmoTransmittance(float h, vec3 d, int steps) {
    vec3 o = vec3(0.0, F.atmo0.x + h, 0.0);
    float t0, t1;
    if (!raySphere(o, d, F.atmo0.y, t0, t1)) return vec3(1.0);
    float g0, g1;
    if (raySphere(o, d, F.atmo0.x, g0, g1) && g0 > 0.0) return vec3(0.0);
    float dt = t1 / float(steps);
    vec3 tau = vec3(0.0);
    for (int i = 0; i < steps; ++i) {
        vec3 x = o + d * ((float(i) + 0.5) * dt);
        tau += atmoExtinction(length(x) - F.atmo0.x) * dt;
    }
    return exp(-tau);
}

float rayleighPhase(float mu) { return 3.0 / (16.0 * PI) * (1.0 + mu * mu); }
float miePhase(float mu, float g) {
    float g2 = g * g;
    return 3.0 / (8.0 * PI) * ((1.0 - g2) * (1.0 + mu * mu)) /
           ((2.0 + g2) * pow(max(1.0 + g2 - 2.0 * g * mu, 1e-4), 1.5));
}

vec3 multiScatter(float h, float muS) {
    vec2 uv = vec2(clamp(muS * 0.5 + 0.5, 0.0, 1.0), clamp(h / (F.atmo0.y - F.atmo0.x), 0.0, 1.0));
    uv = (uv * 31.0 + 0.5) / 32.0;
    return textureLod(uMultiScatter, uv, 0.0).rgb * 1e-3;  // stored x1000 in fp16
}

// Sky radiance (cd/m2) from the camera altitude in direction d. Ground below horizon.
vec3 skyRadiance(vec3 d, vec3 sunDir, int steps, int lightSteps) {
    float h0 = F.atmo1.z;
    vec3 o = vec3(0.0, F.atmo0.x + h0, 0.0);
    float t0, t1;
    if (!raySphere(o, d, F.atmo0.y, t0, t1)) return vec3(0.0);
    float tEnd = t1, g0, g1;
    bool ground = raySphere(o, d, F.atmo0.x, g0, g1) && g0 > 0.0;
    if (ground) tEnd = g0;
    float dt = tEnd / float(steps);
    float mu = dot(d, sunDir);
    float phR = rayleighPhase(mu), phM = miePhase(mu, F.atmoRayleigh.w);
    float mieS = F.atmoMie.x * F.atmoMie.z;
    vec3 sum = vec3(0.0), tau = vec3(0.0);
    for (int i = 0; i < steps; ++i) {
        vec3 x = o + d * ((float(i) + 0.5) * dt);
        float h = length(x) - F.atmo0.x;
        vec3 ext = atmoExtinction(h);
        tau += ext * (0.5 * dt);
        float r = exp(-h / F.atmo0.z), m = exp(-h / F.atmo0.w);
        vec3 sunT = atmoTransmittance(h, sunDir, lightSteps);
        vec3 scatS = F.atmoRayleigh.rgb * r + vec3(mieS * m);
        vec3 ins = (F.atmoRayleigh.rgb * (r * phR) + vec3(mieS * m * phM)) * sunT;
        ins += scatS * multiScatter(h, dot(normalize(x), sunDir));
        sum += ins * exp(-tau) * dt;
        tau += ext * (0.5 * dt);
    }
    vec3 L = sum * F.atmoMie.w;
    if (ground) {
        vec3 x = o + d * tEnd;
        float cosS = max(0.0, dot(normalize(x), sunDir));
        vec3 sunT = atmoTransmittance(0.0, sunDir, lightSteps);
        L += exp(-tau) * sunT * (F.atmoMie.w * cosS * F.atmo1.y / PI);
    }
    return L;
}

// Sky-view LUT mapping: u = azimuth around +Y from +X, v = elevation, square-root
// warped so the horizon gets more texels.
vec2 skyLutUv(vec3 d) {
    float az = atan(d.z, d.x);
    float el = asin(clamp(d.y, -1.0, 1.0));
    float v = 0.5 + 0.5 * sign(el) * sqrt(abs(el) / (0.5 * PI));
    return vec2(az / (2.0 * PI) + 0.5, v);
}
vec3 skyLutDir(vec2 uv) {
    float az = (uv.x - 0.5) * 2.0 * PI;
    float s = uv.y * 2.0 - 1.0;
    float el = sign(s) * s * s * 0.5 * PI;
    return vec3(cos(el) * cos(az), sin(el), cos(el) * sin(az));
}

#endif
