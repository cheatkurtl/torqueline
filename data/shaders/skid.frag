#include "common.glsl"
in vec4 vC;
in float vU;
in vec3 vP;
out vec4 oC;

void main() {
    float e = smoothstep(1.0, .55, abs(vU));
    oC = vec4(vC.rgb * vC.rgb * (uHor.rgb + uSunCol.rgb * uSun.w * .25), vC.a * e * (.7 + .3 * vn(vP.xz * 40.0)));
}
