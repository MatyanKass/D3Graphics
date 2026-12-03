#version 450
#extension GL_GOOGLE_include_directive : require
// d3graphics2d wedge method: one instance per wedge record (g2d_wedge.comp), expanded to
// an oriented box around it, grown by the 1 px filter radius (+ margin).
#define G2D_RASTER
#include "g2d_common.glsl"

layout(location = 0) flat out vec4 r0;
layout(location = 1) flat out vec4 r1;
layout(location = 2) flat out vec4 r2;
layout(location = 3) flat out vec4 r3;

const float GROW = 1.0;  // the tent filter reaches 1 px

void main() {
    uint i = uint(gl_InstanceIndex);
    r0 = wedges[i * 4u];
    r1 = wedges[i * 4u + 1u];
    r2 = wedges[i * 4u + 2u];
    r3 = wedges[i * 4u + 3u];
    vec2 ax, ay;
    vec2 lo, hi;
    if (r2.w < 0.5) {  // haze: box along the middle ray around the 4 points
        vec2 m = 0.5 * ((r1.xy + r1.zw) - (r0.xy + r0.zw));
        ax = length(m) > 1e-6 ? normalize(m) : vec2(1.0, 0.0);
        ay = vec2(-ax.y, ax.x);
        vec2 p[4] = vec2[4](r0.xy, r0.zw, r1.xy, r1.zw);
        lo = vec2(1e30), hi = vec2(-1e30);
        for (int k = 0; k < 4; ++k) {
            vec2 c = vec2(dot(p[k], ax), dot(p[k], ay));
            lo = min(lo, c);
            hi = max(hi, c);
        }
    } else {  // bevel: along the hit chord, inward up to the bevel depth
        vec2 inw = vec2(-r1.x, r1.y);  // inward normal in pixel space (y down)
        vec2 e = r0.zw - r0.xy;
        ax = length(e) > 1e-6 ? normalize(e) : vec2(-inw.y, inw.x);
        ay = inw;
        uint meta = floatBitsToUint(r3.w);
        Shape sh = shapes[meta >> 2];
        float depth_px = max(min(sh.geo.x, 0.1) * pc.ka, 2.0);
        float l0 = dot(r0.xy, ax), l1 = dot(r0.zw, ax);
        float h0 = dot(r0.xy, ay);
        lo = vec2(min(l0, l1), h0);
        hi = vec2(max(l0, l1), h0 + min(depth_px, 64.0));
    }
    lo -= GROW;
    hi += GROW;
    int v = gl_VertexIndex;  // two triangles: 0 1 2, 2 1 3
    int c = v == 0 ? 0 : v == 1 || v == 4 ? 1 : v == 2 || v == 3 ? 2 : 3;
    vec2 q = vec2((c & 1) != 0 ? hi.x : lo.x, (c & 2) != 0 ? hi.y : lo.y);
    vec2 px = ax * q.x + ay * q.y;
    gl_Position = vec4(px / vec2(pc.acc_size) * 2.0 - 1.0, 0.0, 1.0);
}
