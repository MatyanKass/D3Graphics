// Ray query backend (compute shaders): the trace functions rt_core.glsl needs.
#ifndef D3_RT_BACKEND_QUERY_GLSL
#define D3_RT_BACKEND_QUERY_GLSL
#include "rt_core.glsl"

bool rtTraceClosest(vec3 o, vec3 d, float tMin, float tMax, uint mask, out Hit h) {
    h = Hit(0.0, 0u, 0u, vec2(0.0));
    rayQueryEXT q;
    rayQueryInitializeEXT(q, uTlas, gl_RayFlagsOpaqueEXT, mask, o, tMin, d, tMax);
    while (rayQueryProceedEXT(q)) {
    }
    if (rayQueryGetIntersectionTypeEXT(q, true) != gl_RayQueryCommittedIntersectionTriangleEXT) return false;
    h.t = rayQueryGetIntersectionTEXT(q, true);
    h.inst = uint(rayQueryGetIntersectionInstanceCustomIndexEXT(q, true));
    h.prim = uint(rayQueryGetIntersectionPrimitiveIndexEXT(q, true));
    h.bary = rayQueryGetIntersectionBarycentricsEXT(q, true);
    return true;
}

bool rtOccluded(vec3 o, vec3 d, float tMin, float tMax, uint mask) {
    rayQueryEXT q;
    rayQueryInitializeEXT(q, uTlas, gl_RayFlagsOpaqueEXT | gl_RayFlagsTerminateOnFirstHitEXT, mask, o, tMin, d, tMax);
    while (rayQueryProceedEXT(q)) {
    }
    return rayQueryGetIntersectionTypeEXT(q, true) != gl_RayQueryCommittedIntersectionNoneEXT;
}
#endif
