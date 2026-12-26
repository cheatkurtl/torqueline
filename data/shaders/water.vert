#include "common.glsl"
layout(location = 0) in vec2 aQ;
uniform vec4 uRect;
out vec3 vP;
out float vZ;

void main() {
    vP = vec3(mix(uRect.x, uRect.z, aQ.x), 18.0, mix(uRect.y, uRect.w, aQ.y));
    gl_Position = uVP * vec4(vP, 1.0);
    vZ = gl_Position.w;
}
