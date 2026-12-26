#include "common.glsl"
layout(location = 0) in vec2 aQ;
layout(location = 4) in vec4 iA;
layout(location = 5) in vec4 iC;
layout(location = 6) in vec4 iD; // pos size | rgba | stretch xyz, kind
out vec2 vQ;
out vec4 vC;
out vec3 vP;
out float vZ, vK;

void main() {
    vec3 f = normalize(iA.xyz - uCam.xyz), r = normalize(cross(f, vec3(0, 1, 0))), u = cross(r, f);
    vec3 p = iA.xyz;
    float l = length(iD.xyz);
    if (l > .001) {
        vec3 dir = iD.xyz / l, sd = normalize(cross(f, dir));
        p += sd * aQ.x * iA.w + dir * aQ.y * (iA.w + l);
    } else
        p += (r * aQ.x + u * aQ.y) * iA.w;
    vP = p;
    vQ = aQ;
    vC = iC;
    vK = iD.w;
    gl_Position = uVP * vec4(p, 1.0);
    vZ = gl_Position.w;
}
