// d3core checks against known physical values. Run: ctest or ./d3_tests
#include <cstdio>
#include <cstdlib>

#include "d3/core/atmosphere.h"
#include "d3/core/math.h"

using namespace d3;

static int g_fail = 0;
static void check(bool ok, const char* what, double value, double lo, double hi) {
    std::printf("%s %-58s %12.4g  [%g .. %g]\n", ok ? "ok  " : "FAIL", what, value, lo, hi);
    if (!ok) ++g_fail;
}
static void range(const char* what, double v, double lo, double hi) { check(v >= lo && v <= hi, what, v, lo, hi); }

int main() {
    AtmosphereParams p;
    static MultiScatterLUT ms;
    computeMultiScatterLUT(p, ms);

    // Sun position: equinox noon at 55.75N -> altitude ~ 34.25 deg, due south (+Z).
    vec3 s = sunDirection(55.75f, 80.0f, 12.0f);
    range("equinox noon altitude, deg (55.75N)", std::asin(s.y) / kDegToRad, 33.0, 35.5);
    range("equinox noon points south (z)", s.z, 0.8, 1.0);
    vec3 sm = sunDirection(55.75f, 80.0f, 9.0f);
    range("equinox 09:00 is east of south (x > 0)", sm.x, 0.05, 1.0);
    vec3 dec = sunDirection(55.75f, 355.0f, 12.0f);
    range("winter solstice noon altitude, deg", std::asin(dec.y) / kDegToRad, 9.5, 12.0);

    // Direct sun at ground, sun high (zenith): clear sky ~ 100-115 klx.
    vec3 Ez = sunIlluminanceGround(p, 0.0f, vec3(0, 1, 0));
    range("sun at zenith, ground illuminance, klx", luminance(Ez) / 1000.0, 90.0, 120.0);
    // Low sun reddens: blue/red ratio at 5 deg altitude must drop well below 1.
    vec3 low = normalize(vec3(0, std::sin(5 * kDegToRad), std::cos(5 * kDegToRad)));
    vec3 El = sunIlluminanceGround(p, 0.0f, low);
    range("sun at 5 deg: blue/red ratio", El.z / El.x, 0.05, 0.7);

    // Clear-sky zenith luminance with sun at ~40 deg: measured ~1.5-8 kcd/m^2.
    vec3 sun40 = normalize(vec3(0, std::sin(40 * kDegToRad), std::cos(40 * kDegToRad)));
    vec3 Lz = skyRadiance(p, 1.0f, vec3(0, 1, 0), sun40, 24, 8, &ms);
    range("zenith sky luminance, sun 40 deg, kcd/m^2", luminance(Lz) / 1000.0, 1.2, 9.0);
    range("zenith sky is blue (b > r)", Lz.z / Lz.x, 1.2, 10.0);

    // Diffuse horizontal illuminance from the sky (sun 40 deg): ~10-25 klx clear sky.
    double Eh = 0;
    const int nT = 32, nP = 64;
    for (int i = 0; i < nT; ++i) {
        float th = (i + 0.5f) / nT * (kPi / 2);
        for (int j = 0; j < nP; ++j) {
            float ph = (j + 0.5f) / nP * 2 * kPi;
            vec3 d(std::sin(th) * std::cos(ph), std::cos(th), std::sin(th) * std::sin(ph));
            vec3 L = skyRadiance(p, 1.0f, d, sun40, 16, 6, &ms);
            Eh += luminance(L) * std::cos(th) * std::sin(th) * (kPi / 2 / nT) * (2 * kPi / nP);
        }
    }
    range("sky diffuse horizontal illuminance, sun 40 deg, klx", Eh / 1000.0, 8.0, 30.0);

    // Math: inverse round trip.
    mat4 v = lookDir(vec3(1, 2, 3), normalize(vec3(0.3f, -0.2f, -1)), vec3(0, 1, 0));
    mat4 pr = perspectiveRevZ(1.0f, 1.5f, 0.05f);
    mat4 m = pr * v;
    mat4 id = m * inverse(m);
    double err = 0;
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c) err += std::fabs(id.at(r, c) - (r == c ? 1.0 : 0.0));
    range("mat4 inverse round-trip error", err, 0.0, 1e-3);
    // Reverse-Z: a point at the near plane maps to depth 1, far away to ~0.
    vec4 cn = pr * vec4(0, 0, -0.05f, 1);
    range("reverse-Z depth at near plane", cn.z / cn.w, 0.999, 1.001);
    vec4 cf = pr * vec4(0, 0, -1000.0f, 1);
    range("reverse-Z depth at 1 km", cf.z / cf.w, 0.0, 1e-4);

    std::printf("\n%s (%d failed)\n", g_fail ? "FAILED" : "ALL PASSED", g_fail);
    return g_fail ? EXIT_FAILURE : EXIT_SUCCESS;
}
