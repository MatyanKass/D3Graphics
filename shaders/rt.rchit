#version 460
#extension GL_EXT_ray_tracing : require
#extension GL_GOOGLE_include_directive : require
// The only closest-hit shader: records the hit, all shading happens in the raygen shader.
#include "rt_payload.glsl"

layout(location = 0) rayPayloadInEXT RtPayload rtPl;
hitAttributeEXT vec2 rtBary;

void main() {
    rtPl.t = gl_HitTEXT;
    rtPl.inst = uint(gl_InstanceCustomIndexEXT);
    rtPl.prim = uint(gl_PrimitiveID);
    rtPl.hit = 1u;
    rtPl.bary = rtBary;
}
