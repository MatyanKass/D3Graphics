#version 150

// Vanilla 1.20.1 translucent chunk shader + D3 Water: water vertices ride the swell.
// Used when Embeddium is not installed (Embeddium draws chunks with its own shader,
// which the mod patches the same way) and no shader pack is active.

#moj_import <light.glsl>
#moj_import <fog.glsl>
#moj_import <d3water.glsl>

in vec3 Position;
in vec4 Color;
in vec2 UV0;
in ivec2 UV2;
in vec3 Normal;

uniform sampler2D Sampler2;

uniform mat4 ModelViewMat;
uniform mat4 ProjMat;
uniform vec3 ChunkOffset;
uniform int FogShape;

out float vertexDistance;
out vec4 vertexColor;
out vec2 texCoord0;
out vec4 normal;
out vec3 d3_rel;        // position relative to the camera block
out float d3_surface;   // 1 on the water surface

void main() {
    vec3 pos = Position + ChunkOffset;
    vec4 color = Color;
    d3_rel = pos + D3CamFrac.xyz;
    d3_surface = 0.0;
    if (d3_is_water(Color.a)) {
        color.a = 1.0;
        // Only the surface moves: the bottom of a water block sits on a whole number,
        // a full block of water under more water too.
        float f = fract(Position.y);
        if (D3Water.w > 0.0 && f > 0.3) {
            d3_surface = 1.0;
            float dy = d3_vertex_offset(d3_rel, f);
            pos.y += dy;
            d3_rel.y += dy;
        }
    }
    gl_Position = ProjMat * ModelViewMat * vec4(pos, 1.0);

    vertexDistance = fog_distance(ModelViewMat, pos, FogShape);
    vertexColor = color * minecraft_sample_lightmap(Sampler2, UV2);
    texCoord0 = UV0;
    normal = ProjMat * ModelViewMat * vec4(Normal, 0.0);
}
