#include "common.glsl"
#include "light.glsl"
in vec3 vP, vN; in vec4 vC, vM; in float vZ; out vec4 oC;
void main() { vec3 N = normalize(vN); if (dot(N, uCam.xyz - vP) < 0.0) N = -N; vec3 a = vC.rgb; float r = vM.x, m = vM.y, d = vC.a; if (d > .01) { float n = vn(vP.xz * 9.0 + vP.y * 11.0) * .6 + vn(vP.zy * 23.0) * .4; float k = smoothstep(1.0 - d, 1.25 - d, n); a = mix(a, vec3(.16, .105, .06), k * .85); r = mix(r, .95, k); m *= 1.0 - k; }
    r = mix(r, r * .5, uFog.w * .7); vec3 c = shade(a, N, vP, r, m, .75 + .25 * N.y, vZ, 0.0) + a * vM.z * vM.w * 14.0; oC = vec4(applyFog(c, vP), 1.0); }
