#version 460
#extension GL_EXT_ray_tracing : require
// Shadow rays skip the closest-hit shader; reaching the miss shader means "visible".
layout(location = 1) rayPayloadInEXT uint rtVisible;

void main() { rtVisible = 1u; }
