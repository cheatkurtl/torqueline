#include "common.glsl"
layout(location = 0) in vec2 aQ;
layout(location = 4) in vec4 iA;
layout(location = 5) in vec4 iB;
uniform vec4 uImp[4];
uniform vec4 uFadeR; // near, near fade, far, -
#ifdef DEPTH
uniform mat4 uLVP;
#endif
out vec3 vP;
out vec2 vUV;
out float vZ, vFade, vYaw, vTint;

void main() {
    int k = int(iB.z + .5);
    vec3 c = iA.xyz;
    float d = distance(c.xz, uCam.xz);
    float f = sat((d - uFadeR.x) / uFadeR.y) * (1.0 - sat((d - uFadeR.z) / (uFadeR.z * .12)));
#ifdef DEPTH
    vec3 to = vec3(uSun.x, 0.0, uSun.z);
    f = d < uFadeR.x ? 0.0 : 1.0;
#else
    vec3 to = vec3(uCam.x - c.x, 0.0, uCam.z - c.z);
#endif
    to = normalize(to + vec3(1e-4, 0.0, 0.0));
    vec3 r = vec3(to.z, 0.0, -to.x);
    float hw = uImp[k].x * iA.w, h = uImp[k].y * iA.w;
    vP = c + r * aQ.x * hw + vec3(0.0, aQ.y * h, 0.0);
    vFade = f;
    float a = atan(to.x, to.z) - iB.x;
    float v = floor(fract(a / (2.0 * PI) + 1.0 + .0625) * 8.0);
    vYaw = iB.x + v * PI / 4.0 - atan(to.x, to.z);
    vYaw = iB.x;
    vUV = vec2((v + aQ.x * .5 + .5) / 8.0, (float(k) + clamp(aQ.y, .004, .996)) / 4.0);
    vTint = iB.y;
#ifdef DEPTH
    gl_Position = f <= 0.0 ? vec4(2, 2, 2, 1) : uLVP * vec4(vP, 1.0);
    vZ = 0.0;
#else
    gl_Position = f <= 0.0 ? vec4(2, 2, 2, 1) : uVP * vec4(vP, 1.0);
    vZ = gl_Position.w;
#endif
}
