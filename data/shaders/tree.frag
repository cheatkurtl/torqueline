#include "common.glsl"
#ifndef DEPTH
#include "light.glsl"
#endif
in vec3 vP, vN;
in vec4 vC;
in vec2 vUV;
in float vZ, vLeaf, vFade;
uniform sampler2D tLeaf;
#ifndef DEPTH
#ifdef BAKE
layout(location = 0) out vec4 oC;
layout(location = 1) out vec4 oN;
#else
out vec4 oC;
#endif
#endif
void main() {
    vec4 t = vLeaf > .5 ? texture(tLeaf, vUV) : vec4(1);
    if (t.a < .42)
        discard;
#ifdef DEPTH
}
#else
#ifdef BAKE
    oC = vec4(sqrt(vC.rgb * t.rgb * vC.a), 1.0);
    oN = vec4(normalize(vN) * .5 + .5, vLeaf);
#else
    if (vFade < 1.0 && ign(gl_FragCoord.xy) > vFade)
        discard;
    vec3 N = normalize(vN);
    if (vLeaf < .5 && !gl_FrontFacing)
        N = -N;
    vec3 c = shade(vC.rgb * t.rgb, N, vP, vLeaf > .5 ? .62 : .9, 0.0, vC.a, vZ, vLeaf);
    oC = vec4(applyFog(c, vP), 1.0);
#endif
}
#endif
