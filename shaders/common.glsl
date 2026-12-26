// Shared declarations. Must match d3graphics/src/frame_data.h (std140, vec4 only).
#ifndef D3_COMMON_GLSL
#define D3_COMMON_GLSL

// 16 bit float for colours and weights in the variants compiled with D3_HALF, else plain float. Holds 11 bits, up to 65504:
// not for positions, nor for light in cd/m2.
#ifdef D3_HALF
#extension GL_EXT_shader_explicit_arithmetic_types_float16 : require
#define hfloat float16_t
#define hvec2 f16vec2
#define hvec3 f16vec3
#define hvec4 f16vec4
#else
#define hfloat float
#define hvec2 vec2
#define hvec3 vec3
#define hvec4 vec4
#endif

#define PI 3.14159265358979323846

layout(std140, set = 0, binding = 0) uniform Frame {
    mat4 viewProj;
    mat4 invViewProj;
    mat4 view;
    mat4 shadowViewProj;
    vec4 camPos;            // xyz camera, w time (s)
    vec4 sunDir;            // xyz to sun, w angular radius (rad)
    vec4 sunIlluminance;    // rgb lux on a surface facing the sun at the camera altitude, w unused
    vec4 ambientCube[6];    // rgb exterior irradiance (lux) for +X -X +Y -Y +Z -Z normals
    vec4 windowMin;         // xyz inner opening min, w glass transmittance for the sun
    vec4 windowMax;         // xyz inner opening max, w glass transmittance diffuse
    vec4 windowRadiance;    // rgb mean radiance through the opening (cd/m2), w enabled
    vec4 roomMin;           // xyz interior min
    vec4 roomMax;           // xyz interior max
    vec4 indirect;          // rgb interior interreflected illuminance (lux), w unused
    vec4 lampPos;           // xyz, w radius (m)
    vec4 lampIntensity;     // rgb luminous intensity (cd), w on
    vec4 shadowParams;      // x texel (m), y depth range (m), z search radius (texels), w samples
    vec4 shadowExtra;       // x normal bias (texels), y depth bias, z enabled, w noise for the compact frame format, 0: none
    vec4 screen;            // w, h, 1/w, 1/h of the render target
    vec4 exposureCtl;       // x manual EV100, y mode (0 auto, 1 manual), z EV comp, w dt
    vec4 post;              // x saturation, y contrast, z dither, w output transform
    vec4 atmo0;             // groundR, topR, rayleighH, mieH
    vec4 atmoRayleigh;      // rgb scattering, w mieG
    vec4 atmoMie;           // x scattering, y extinction, z aerosol, w sun TOA illuminance
    vec4 atmoOzone;         // rgb absorption, w center
    vec4 atmo1;             // x ozone half width, y ground albedo, z camera altitude, w unused
    vec4 nightSky;          // rgb radiance floor at night (cd/m2)
    vec4 aoParams;          // x radius (m), y power, z enabled, w samples
    mat4 prevViewProj;      // previous frame, unjittered (TAA reprojection)
    mat4 invShadowViewProj; // light clip -> world (RSM texel positions)
    vec4 taa;               // x,y jitter (pixels), z frame index, w 1 = reset history
    vec4 giParams;          // x gather radius (m), y samples, z enabled, w strength
    vec4 sunRadiance;       // rgb sun illuminance for the RSM (lux), w light-space square side (m)
    mat4 lampViewProj;      // ceiling lamp shadow (perspective, forward Z, looking down)
    vec4 lampShadowParams;  // x near, y far, z tan(fov/2), w enabled
    vec4 lampDir;           // xyz emission axis (flat fixture: down), w 1 = cosine (disk) emitter
    vec4 ssr;               // x enabled, y max steps, z max distance (m), w camera near plane
    mat4 reflViewProj;      // camera mirrored in the window glass plane
    vec4 reflPlane;         // xyz normal (into the room), w = -dot(n, point): keep dot(n,P)+w > 0
    vec4 bloom;             // x bloom strength (0 = off), y 1 / number of levels, z window glass plane z (0 none), w auto white balance strength (0 off)
    vec4 rt;                // ray tracing: x 1 = opaque uses the RT sun shadow mask, y dispersion mode (0/1/2), z max interfaces, w water instance index (-1 none)
    vec4 rtRect;            // RT glass/water pass: x, y first pixel, z, w size (screen box of the transmissive objects)
    vec4 glassProbe;        // cube of the surroundings for bent rays: xyz centre, w 1 = all six faces drawn
    vec4 probeOther;        // xyz: centre of the other cube, being drawn; or w > 0: the share it still has in the picture
    mat4 probeViewProj[6];  // its faces, +X -X +Y -Y +Z -Z, reverse-Z infinite
    vec4 fluxLevel[5];      // volume of indirect light: corner of each level (world, m), w its cell (m)
    vec4 fluxInfo;          // x cells per side, y levels, z lux per unit, w roughness from which gloss takes the diffuse light
} F;

// Only exposure.comp writes it. Said to the compiler, so that a read may be cached.
#ifndef D3_WRITES_EXPOSURE
#define D3_EXPOSURE_ACCESS readonly
#else
#define D3_EXPOSURE_ACCESS
#endif
layout(std430, set = 0, binding = 4) D3_EXPOSURE_ACCESS buffer Exposure {
    float ev100;
    float exposure;   // multiply radiance by this before writing HDR (pre-exposure)
    float avgLum;
    float pad;
    vec4 wb;          // rgb white-balance gains (auto white balance), applied before tonemapping
} E;

float sq(float x) { return x * x; }
float luma(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }

// Interleaved gradient noise (Jimenez 2014)
float ign(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }
// Same, animated per frame so TAA averages the pattern away.
float ignT(vec2 p) { return ign(p + 5.588238 * mod(F.taa.z, 64.0)); }
// Colour on its way into the lit frame. In the compact format (6, 6, 5 bits of mantissa) noise of about one step hides the
// steps, which would show as bands on plain walls; TAA averages it away.
vec3 forFrame(vec3 c, vec2 pixel) { return c * (1.0 + (ignT(pixel + 31.0) - 0.5) * F.shadowExtra.w * vec3(1.0, 1.0, 2.0)); }

#endif
