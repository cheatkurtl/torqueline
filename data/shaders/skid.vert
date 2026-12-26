#include "common.glsl"
layout(location = 0) in vec4 aP;
layout(location = 1) in vec4 aC;
out vec4 vC;
out float vU;
out vec3 vP;

void main() {
    vP = aP.xyz;
    vU = aP.w;
    vC = aC;
    gl_Position = uVP * vec4(aP.xyz, 1.0);
}
