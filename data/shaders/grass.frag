#include "common.glsl"
#include "light.glsl"
in vec3 vP, vN, vC;
in float vZ;
out vec4 oC;

void main() {
    vec3 c = shade(vC, normalize(vN), vP, .7, 0.0, .9, vZ, .8);
    oC = vec4(applyFog(c, vP), 1.0);
}
