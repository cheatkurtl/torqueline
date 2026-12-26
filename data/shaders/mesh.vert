#include "common.glsl"
layout(location = 0) in vec3 aP;
layout(location = 1) in vec4 aN;
layout(location = 2) in vec4 aC;
layout(location = 3) in vec4 aM; // material: rough, metal, emissive, paint slot
layout(location = 4) in mat4 iM;
layout(location = 8) in vec4 iC1;
layout(location = 9) in vec4 iC2;
layout(location = 10) in vec4 iC3; // livery: rgb x3; iC1.a emissive, iC2.a dirt
out vec3 vP, vN;
#ifdef PICTURES
layout(location = 11) in vec3 aT; // imported models: u, v, picture + 1
out vec3 vT;
#endif
out vec4 vC, vM;
out float vZ;

void main() {
    vec4 w = iM * vec4(aP, 1.0);
    vP = w.xyz;
    vN = mat3(iM) * aN.xyz;
#ifdef PICTURES
    vT = aT;
#endif
    int slot = int(aM.w * 255.0 + .5);
    vec3 c = slot == 1 ? iC1.rgb : slot == 2 ? iC2.rgb : slot == 3 ? iC3.rgb : aC.rgb * aC.rgb;
    vC = vec4(c * aC.a, iC2.a);
    vM = vec4(aM.xyz, slot == 4 ? iC1.a : 1.0);
    gl_Position = uVP * w;
    vZ = gl_Position.w;
}
