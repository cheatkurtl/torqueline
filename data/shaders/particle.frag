#include "common.glsl"
in vec2 vQ;
in vec4 vC;
in vec3 vP;
in float vZ, vK;
out vec4 oC;

void main() {
    float r2 = dot(vQ, vQ);
    if (r2 > 1.0)
        discard;
    vec3 amb = uHor.rgb * .55 + uZen.rgb * .35 + uSunCol.rgb * uSun.w * .20;
    if (vK < .5) {
        float n = vn(vQ * 2.3 + vC.a * 17.0 + vP.xz * .7);
        float a = vC.a * pow(1.0 - r2, 1.5) * (.45 + .8 * n) * smoothstep(.2, 1.4, vZ);
        oC = vec4(applyFog(vC.rgb * amb, vP), a);
    } else if (vK < 1.5)
        oC = vec4(applyFog(vC.rgb * amb * (.6 + .5 * vQ.y), vP), vC.a);
    else
        oC = vec4(vC.rgb * 9.0 * (1.0 - r2), vC.a);
}
