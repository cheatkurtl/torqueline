#include "common.glsl"
layout(location = 0) in vec3 aP;
layout(location = 1) in vec4 aN;
layout(location = 2) in vec4 aC;
layout(location = 3) in vec4 aM; // aM.xy = uv, aM.z = flutter, aM.w = is leaf
layout(location = 4) in vec4 iA;
layout(location = 5) in vec4 iB; // pos+scale, yaw tint kind fade
#ifdef DEPTH
uniform mat4 uLVP;
#endif
out vec3 vP, vN;
out vec4 vC;
out vec2 vUV;
out float vZ, vLeaf, vFade;

void main() {
    float c = cos(iB.x), s = sin(iB.x);
    mat2 R = mat2(c, -s, s, c);
    vec3 p = aP;
    vec3 n = aN.xyz;
    p.xz = R * p.xz;
    n.xz = R * n.xz;
    p *= iA.w;
    float sway = uWind.z * p.y * p.y * .0011, t = uCam.w;
    vec2 w = uWind.xy * sway * (1.0 + .6 * sin(t * 1.3 + iA.x * .13 + iA.z * .11));
    p.xz += w;
    p += n * aM.z * uWind.z * .05 * sin(t * 6.0 + dot(aP, vec3(5.0, 3.0, 7.0)) + iA.x);
    vP = iA.xyz + p;
    vN = n;
    float ti = iB.y;
    vC = vec4(aC.rgb * aC.rgb * mix(vec3(.72, .84, .62), vec3(1.22, 1.08, .95), ti), aC.a);
    vUV = aM.xy;
    vLeaf = aM.w;
    vFade = iB.w;
#ifdef DEPTH
    gl_Position = uLVP * vec4(vP, 1.0);
    vZ = 0.0;
#else
    gl_Position = uVP * vec4(vP, 1.0);
    vZ = gl_Position.w;
#endif
}
