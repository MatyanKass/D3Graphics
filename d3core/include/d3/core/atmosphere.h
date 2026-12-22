// Physical sky: sun position, single-scattering atmosphere (Rayleigh + Mie + ozone),
// photometric units. The same model lives in shaders/atmosphere.glsl; keep them in sync.
//
// Units: lengths in metres, radiance in cd/m^2 per RGB channel (channels are treated
// as luminance-weighted primaries, white = equal), illuminance in lux.
#pragma once

#include "math.h"

namespace d3 {

struct AtmosphereParams {
    float groundRadius = 6360e3f;
    float topRadius = 6460e3f;
    vec3 rayleighScattering{5.802e-6f, 13.558e-6f, 33.100e-6f};
    float rayleighScaleHeight = 8000.0f;
    float mieScattering = 3.996e-6f;
    float mieExtinction = 4.440e-6f;
    float mieScaleHeight = 1200.0f;
    float mieG = 0.8f;
    // Aerosol amount relative to Hillaire's very clean reference (1 = pristine air).
    // 10 gives ~9.5 klx diffuse horizontal illuminance at 40 deg sun, the low end of
    // measured clear skies (10-20 klx); higher = hazier. Owner-facing "air clarity".
    float aerosol = 10.0f;
    vec3 ozoneAbsorption{0.650e-6f, 1.881e-6f, 0.085e-6f};
    float ozoneCenter = 25e3f;
    float ozoneHalfWidth = 15e3f;
    // Solar illuminance at the top of the atmosphere, lux (~128 klx).
    float sunIlluminanceTOA = 128000.0f;
    float sunAngularRadius = 0.004654f;  // 0.2667 deg -> 0.53 deg diameter
    float groundAlbedo = 0.25f;
};

// Sun direction (unit vector pointing TO the sun) for latitude (deg), day of year
// (1..365) and local solar time in hours. Simplified NOAA model, good to ~0.5 deg.
inline vec3 sunDirection(float latitudeDeg, float dayOfYear, float solarHours) {
    float decl = 23.44f * kDegToRad * std::sin(2.0f * kPi * (284.0f + dayOfYear) / 365.0f);
    float hourAngle = (solarHours - 12.0f) * 15.0f * kDegToRad;
    float lat = latitudeDeg * kDegToRad;
    float sinAlt = std::sin(lat) * std::sin(decl) + std::cos(lat) * std::cos(decl) * std::cos(hourAngle);
    float alt = std::asin(clampf(sinAlt, -1.0f, 1.0f));
    // Azimuth measured from north, clockwise (east = 90 deg).
    float cosAz = (std::sin(decl) - std::sin(alt) * std::sin(lat)) / (std::cos(alt) * std::cos(lat) + 1e-6f);
    float az = std::acos(clampf(cosAz, -1.0f, 1.0f));
    if (hourAngle > 0) az = 2.0f * kPi - az;
    // World: +X east, +Z south, +Y up. North = -Z.
    float ca = std::cos(alt);
    return normalize(vec3(ca * std::sin(az), std::sin(alt), -ca * std::cos(az)));
}

namespace atmo_detail {
inline bool raySphere(vec3 o, vec3 d, float r, float& t0, float& t1) {
    float b = dot(o, d);
    float c = dot(o, o) - r * r;
    float disc = b * b - c;
    if (disc < 0) return false;
    float s = std::sqrt(disc);
    t0 = -b - s;
    t1 = -b + s;
    return true;
}
inline vec3 extinctionAt(const AtmosphereParams& p, float h) {
    float r = std::exp(-h / p.rayleighScaleHeight);
    float m = std::exp(-h / p.mieScaleHeight);
    float oz = std::fmax(0.0f, 1.0f - std::fabs(h - p.ozoneCenter) / p.ozoneHalfWidth);
    return p.rayleighScattering * r + vec3(p.mieExtinction * p.aerosol * m) + p.ozoneAbsorption * oz;
}
}  // namespace atmo_detail

// Transmittance from point at altitude h (m) towards direction d (unit).
inline vec3 atmosphereTransmittance(const AtmosphereParams& p, float h, vec3 d, int steps = 24) {
    using namespace atmo_detail;
    vec3 o(0, p.groundRadius + h, 0);
    float t0, t1;
    if (!raySphere(o, d, p.topRadius, t0, t1)) return vec3(1.0f);
    float g0, g1;
    if (raySphere(o, d, p.groundRadius, g0, g1) && g0 > 0) return vec3(0.0f);
    float len = t1;
    float dt = len / float(steps);
    vec3 tau(0.0f);
    for (int i = 0; i < steps; ++i) {
        vec3 x = o + d * ((float(i) + 0.5f) * dt);
        float hh = length(x) - p.groundRadius;
        tau += extinctionAt(p, hh) * dt;
    }
    return vexp(-tau);
}

inline float rayleighPhase(float mu) { return 3.0f / (16.0f * kPi) * (1.0f + mu * mu); }
inline float miePhase(float mu, float g) {
    // Cornette-Shanks
    float g2 = g * g;
    return 3.0f / (8.0f * kPi) * ((1.0f - g2) * (1.0f + mu * mu)) /
           ((2.0f + g2) * std::pow(std::fmax(1.0f + g2 - 2.0f * g * mu, 1e-4f), 1.5f));
}

// Multiple-scattering LUT (Hillaire 2020, "A Scalable and Production Ready Sky and
// Atmosphere Rendering Technique"): psi_ms(h, cos sun zenith) is the radiance added
// by all orders >= 2, assuming isotropic phase for those orders. Stored per unit of
// sun illuminance; multiply by sunIlluminanceTOA.
struct MultiScatterLUT {
    static constexpr int kSizeH = 32, kSizeMu = 32;
    vec3 data[kSizeH * kSizeMu];
    vec3 sample(const AtmosphereParams& p, float h, float muS) const {
        float u = clampf(muS * 0.5f + 0.5f, 0.0f, 1.0f) * (kSizeMu - 1);
        float v = clampf(h / (p.topRadius - p.groundRadius), 0.0f, 1.0f) * (kSizeH - 1);
        int u0 = int(u), v0 = int(v);
        int u1 = u0 + 1 < kSizeMu ? u0 + 1 : u0, v1 = v0 + 1 < kSizeH ? v0 + 1 : v0;
        float fu = u - u0, fv = v - v0;
        vec3 a = data[v0 * kSizeMu + u0] * (1 - fu) + data[v0 * kSizeMu + u1] * fu;
        vec3 b = data[v1 * kSizeMu + u0] * (1 - fu) + data[v1 * kSizeMu + u1] * fu;
        return a * (1 - fv) + b * fv;
    }
};

inline vec3 scatteringAt(const AtmosphereParams& p, float h) {
    return p.rayleighScattering * std::exp(-h / p.rayleighScaleHeight) +
           vec3(p.mieScattering * p.aerosol * std::exp(-h / p.mieScaleHeight));
}

inline void computeMultiScatterLUT(const AtmosphereParams& p, MultiScatterLUT& lut) {
    using namespace atmo_detail;
    const int kDirs = 64, kSteps = 20;
    for (int iy = 0; iy < MultiScatterLUT::kSizeH; ++iy) {
        float h = (p.topRadius - p.groundRadius) * float(iy) / (MultiScatterLUT::kSizeH - 1);
        h = std::fmax(h, 1.0f);
        for (int ix = 0; ix < MultiScatterLUT::kSizeMu; ++ix) {
            float muS = float(ix) / (MultiScatterLUT::kSizeMu - 1) * 2.0f - 1.0f;
            vec3 sunDir(std::sqrt(std::fmax(0.0f, 1 - muS * muS)), muS, 0.0f);
            vec3 o(0, p.groundRadius + h, 0);
            vec3 L2(0.0f), fms(0.0f);
            for (int k = 0; k < kDirs; ++k) {
                // Fibonacci sphere
                float z = 1.0f - 2.0f * (k + 0.5f) / kDirs;
                float r = std::sqrt(std::fmax(0.0f, 1 - z * z));
                float ph = k * 2.39996323f;
                vec3 d(r * std::cos(ph), z, r * std::sin(ph));
                float t0, t1;
                if (!raySphere(o, d, p.topRadius, t0, t1)) continue;
                float tEnd = t1, g0, g1;
                bool ground = raySphere(o, d, p.groundRadius, g0, g1) && g0 > 0;
                if (ground) tEnd = g0;
                float dt = tEnd / kSteps;
                vec3 tau(0.0f);
                for (int s = 0; s < kSteps; ++s) {
                    vec3 x = o + d * ((s + 0.5f) * dt);
                    float hh = length(x) - p.groundRadius;
                    vec3 ext = extinctionAt(p, hh);
                    tau += ext * (0.5f * dt);
                    vec3 T = vexp(-tau);
                    vec3 sc = scatteringAt(p, hh);
                    vec3 sunT = atmosphereTransmittance(p, hh, sunDir, 12);
                    L2 += T * sc * sunT * (dt / (4.0f * kPi));
                    fms += T * sc * (dt / (4.0f * kPi));
                    tau += ext * (0.5f * dt);
                }
                if (ground) {
                    vec3 x = o + d * tEnd;
                    float cosS = std::fmax(0.0f, dot(normalize(x), sunDir));
                    vec3 sunT = atmosphereTransmittance(p, 0.0f, sunDir, 12);
                    L2 += vexp(-tau) * sunT * (cosS * p.groundAlbedo / kPi);
                }
            }
            // Outer integral over the sphere with the isotropic phase p_u = 1/(4 pi):
            // sum * (4 pi / N) * p_u = sum / N. L2 already carries p_u at the inner
            // scattering point; fms (eq. 7) does not need the inner one, so it was
            // accumulated with 1/(4 pi) and gets the 4 pi / N weight.
            L2 *= 1.0f / kDirs;
            fms *= 4.0f * kPi / kDirs;
            vec3 psi(L2.x / (1 - fms.x), L2.y / (1 - fms.y), L2.z / (1 - fms.z));
            lut.data[iy * MultiScatterLUT::kSizeMu + ix] = psi;
        }
    }
}

// Sky radiance (cd/m^2) seen from altitude h in direction d: single scattering plus
// the multiple-scattering term from `ms` when given. Below the horizon adds light
// reflected by a Lambertian ground.
inline vec3 skyRadiance(const AtmosphereParams& p, float h, vec3 d, vec3 sunDir, int steps = 24, int lightSteps = 8,
                        const MultiScatterLUT* ms = nullptr) {
    using namespace atmo_detail;
    vec3 o(0, p.groundRadius + h, 0);
    float t0, t1;
    if (!raySphere(o, d, p.topRadius, t0, t1)) return vec3(0.0f);
    float tEnd = t1;
    float g0, g1;
    bool hitsGround = raySphere(o, d, p.groundRadius, g0, g1) && g0 > 0;
    if (hitsGround) tEnd = g0;
    float dt = tEnd / float(steps);
    float mu = dot(d, sunDir);
    float phR = rayleighPhase(mu), phM = miePhase(mu, p.mieG);
    vec3 sum(0.0f), tauView(0.0f);
    for (int i = 0; i < steps; ++i) {
        vec3 x = o + d * ((float(i) + 0.5f) * dt);
        float hh = length(x) - p.groundRadius;
        vec3 ext = extinctionAt(p, hh);
        tauView += ext * (0.5f * dt);
        vec3 sunT = atmosphereTransmittance(p, hh, sunDir, lightSteps);
        float r = std::exp(-hh / p.rayleighScaleHeight);
        float m = std::exp(-hh / p.mieScaleHeight);
        vec3 scat = p.rayleighScattering * (r * phR) + vec3(p.mieScattering * p.aerosol * m * phM);
        vec3 inscatter = scat * sunT;
        if (ms) inscatter += scatteringAt(p, hh) * ms->sample(p, hh, dot(normalize(x), sunDir));
        sum += inscatter * vexp(-tauView) * dt;
        tauView += ext * (0.5f * dt);
    }
    vec3 L = sum * p.sunIlluminanceTOA;
    if (hitsGround) {
        vec3 x = o + d * tEnd;
        vec3 n = normalize(x);
        float cosS = std::fmax(0.0f, dot(n, sunDir));
        vec3 sunT = atmosphereTransmittance(p, 0.0f, sunDir, lightSteps);
        L += vexp(-tauView) * sunT * (p.sunIlluminanceTOA * cosS * p.groundAlbedo / kPi);
    }
    return L;
}

// Illuminance (lux) from the sun at ground level on a surface facing the sun.
inline vec3 sunIlluminanceGround(const AtmosphereParams& p, float h, vec3 sunDir) {
    return atmosphereTransmittance(p, h, sunDir) * p.sunIlluminanceTOA;
}

}  // namespace d3
