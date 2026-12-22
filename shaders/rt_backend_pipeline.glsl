// Ray tracing pipeline backend (raygen shaders): the trace functions rt_core.glsl needs.
// Shader binding table: miss 0 = rt.rmiss, miss 1 = rt_shadow.rmiss, hit group 0 = rt.rchit.
#ifndef D3_RT_BACKEND_PIPELINE_GLSL
#define D3_RT_BACKEND_PIPELINE_GLSL
#include "rt_core.glsl"
#include "rt_payload.glsl"

layout(location = 0) rayPayloadEXT RtPayload rtPl;
layout(location = 1) rayPayloadEXT uint rtVisible;

bool rtTraceClosest(vec3 o, vec3 d, float tMin, float tMax, uint mask, out Hit h) {
    rtPl.hit = 0u;
    traceRayEXT(uTlas, gl_RayFlagsOpaqueEXT, mask, 0, 0, 0, o, tMin, d, tMax, 0);
    h = Hit(rtPl.t, rtPl.inst, rtPl.prim, rtPl.bary);
    return rtPl.hit != 0u;
}

bool rtOccluded(vec3 o, vec3 d, float tMin, float tMax, uint mask) {
    rtVisible = 0u;
    traceRayEXT(uTlas, gl_RayFlagsOpaqueEXT | gl_RayFlagsTerminateOnFirstHitEXT | gl_RayFlagsSkipClosestHitShaderEXT,
                mask, 0, 0, 1, o, tMin, d, tMax, 1);
    return rtVisible == 0u;
}
#endif
