// Optics of glass and water shared by the ray traced and the screen-space glass: exact Fresnel,
// index of refraction per colour channel, absorption, "is this point in the water".
// Needs materials.glsl and water.glsl.
#ifndef D3_GLASS_OPTICS_GLSL
#define D3_GLASS_OPTICS_GLSL

// Exact unpolarised Fresnel reflectance; eta = n1 / n2. Returns 1 on total internal reflection.
float fresnelExact(float cosI, float eta, out float cosT) {
    float sinT2 = eta * eta * (1.0 - cosI * cosI);
    if (sinT2 >= 1.0) { cosT = 0.0; return 1.0; }
    cosT = sqrt(1.0 - sinT2);
    float rs = (eta * cosI - cosT) / (eta * cosI + cosT);
    float rp = (cosI - eta * cosT) / (cosI + eta * cosT);
    return 0.5 * (rs * rs + rp * rp);
}

// (n_d, Abbe V_d). MaterialGPU::extra: y = IOR (0 -> 1.52), z = Abbe (0 = no dispersion),
// w = flags (bit 0 thin sheet).
vec2 materialIor(uint id) {
    vec4 e = mats[id].extra;
    return vec2(e.y > 0.0 ? e.y : 1.52, max(e.z, 0.0));
}
// Beer-Lambert absorption inside the solid, 1/m (Material::absorption; default: soda-lime, slightly green).
vec3 materialAbsorption(uint id) { return mats[id].glass.rgb; }
bool materialThin(uint id) { return (uint(mats[id].extra.w + 0.5) & 1u) != 0u; }
const vec2 kWaterIor = vec2(1.333, 55.7);
const vec2 kAirIor = vec2(1.0, 0.0);
const float kThinGlassThickness = 0.004;         // m

// Refractive index for colour channel ch (0 R 650 nm, 1 G 550 nm, 2 B 450 nm) from a
// Cauchy fit n = A + B / lambda^2 through n_d (587.6 nm) and V_d = (n_d - 1) / (n_F - n_C).
// ch < 0 or V = 0: n_d.
float iorAt(vec2 ndV, int ch) {
    if (ch < 0 || ndV.y <= 0.0) return ndV.x;
    const float lF = 0.4861, lC = 0.6563, ld = 0.5876;
    float B = (ndV.x - 1.0) / ndV.y / (1.0 / (lF * lF) - 1.0 / (lC * lC));
    float A = ndV.x - B / (ld * ld);
    float l = ch == 0 ? 0.65 : (ch == 1 ? 0.55 : 0.45);
    return A + B / (l * l);
}

// Cauchy slope dn/ds, s = 1 / lambda^2 (um^-2): n(s) = A + B s. 0 without dispersion.
float iorSlope(vec2 ndV) {
    if (ndV.y <= 0.0) return 0.0;
    const float lF = 0.4861, lC = 0.6563;
    return (ndV.x - 1.0) / ndV.y / (1.0 / (lF * lF) - 1.0 / (lC * lC));
}
// s of the R and B samples relative to G (650 / 450 nm against 550 nm).
const float kDsR = 1.0 / (0.65 * 0.65) - 1.0 / (0.55 * 0.55);
const float kDsB = 1.0 / (0.45 * 0.45) - 1.0 / (0.55 * 0.55);

// Is P inside the water body (local box under the height field)?
bool insideWater(vec3 P) {
    if (Wt.size.z < 2.0) return false;  // no water in the scene
    mat4 M = Wt.toWorld;
    vec3 l = transpose(mat3(M)) * (P - M[3].xyz);  // placement is rigid
    vec2 hs = Wt.size.xy * 0.5;
    if (abs(l.x) > hs.x + 1e-4 || abs(l.z) > hs.y + 1e-4 || l.y < -1e-4) return false;
    vec2 n = Wt.size.zw;
    vec2 g = clamp((l.xz / Wt.size.xy + 0.5) * (n - 1.0), vec2(0.0), n - 1.0);
    ivec2 c = ivec2(floor(g));
    vec2 f = g - vec2(c);
    float h = mix(mix(waterH(c), waterH(c + ivec2(1, 0)), f.x), mix(waterH(c + ivec2(0, 1)), waterH(c + ivec2(1, 1)), f.x), f.y);
    return l.y < h;
}

#endif
