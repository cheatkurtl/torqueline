#include "common.glsl"
in vec3 vP;
in vec2 vUV;
in float vZ, vFade, vYaw, vTint;
uniform sampler2D tImpC, tImpN;
#ifdef DEPTH
void main() {
    if (texture(tImpC, vUV).a < .4)
        discard;
}
#else
#include "light.glsl"
out vec4 oC;

void main() {
    vec4 t = texture(tImpC, vUV);
    if (t.a < .38)
        discard;
    if (vFade < 1.0 && 1.0 - ign(gl_FragCoord.xy) > vFade)
        discard;
    vec4 nt = texture(tImpN, vUV);
    vec3 n = nt.xyz * 2.0 - 1.0;
    float c = cos(vYaw), s = sin(vYaw);
    n.xz = mat2(c, -s, s, c) * n.xz;
    vec3 a = t.rgb * t.rgb / max(t.a * t.a, .2) * mix(vec3(.72, .84, .62), vec3(1.22, 1.08, .95), vTint);
    vec3 col = shade(a, normalize(n), vP, .8, 0.0, .9, vZ, nt.a * .8);
    oC = vec4(applyFog(col, vP), 1.0);
}
#endif
