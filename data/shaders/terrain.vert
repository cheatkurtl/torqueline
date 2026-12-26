#include "common.glsl"
#include "height.glsl"
layout(location = 0) in vec2 aGrid;
layout(location = 1) in vec4 iNode; // xz origin, size, lod range
out vec3 vP;
out float vZ;

void main() {
    vec2 p = iNode.xy + aGrid * iNode.z;
    float cell = iNode.z / 32.0, y0 = textureLod(tHeight, (p + 4096.0) / 8192.0, 0.0).r;
    float d = distance(vec3(p.x, y0, p.y), uCam.xyz);
    float m = sat((d - iNode.w * .72) / (iNode.w * .26));
    vec2 odd = fract(aGrid * 16.0) * 2.0;
    p -= odd * cell * m; // CDLOD: slide odd vertices onto the coarser grid
    vP = vec3(p.x, worldHeight(p), p.y);
    gl_Position = uVP * vec4(vP, 1.0);
    vZ = gl_Position.w;
}
