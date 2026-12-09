#version 150

// Vanilla 1.20.1 translucent chunk shader + D3 Water: per-pixel light on the moving surface.

#moj_import <fog.glsl>
#moj_import <d3water.glsl>

uniform sampler2D Sampler0;

uniform vec4 ColorModulator;
uniform float FogStart;
uniform float FogEnd;
uniform vec4 FogColor;

in float vertexDistance;
in vec4 vertexColor;
in vec2 texCoord0;
in vec4 normal;
in vec3 d3_rel;
in float d3_surface;

out vec4 fragColor;

void main() {
    vec4 color = texture(Sampler0, texCoord0) * vertexColor * ColorModulator;
    if (d3_surface > 0.5 && D3Water.w > 0.0) {
        color = d3_shade(color, d3_rel, vertexColor.rgb);
    }
    fragColor = linear_fog(color, vertexDistance, FogStart, FogEnd, FogColor);
}
