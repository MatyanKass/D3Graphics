// Ray payload of the pipeline backend: the closest hit writes the plain hit record.
#ifndef D3_RT_PAYLOAD_GLSL
#define D3_RT_PAYLOAD_GLSL
struct RtPayload {
    float t;
    uint inst;
    uint prim;
    uint hit;
    vec2 bary;
};
#endif
