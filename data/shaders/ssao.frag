#include "common.glsl"
in vec2 vUV;
out vec4 oC;
uniform sampler2D tDepth;
uniform vec2 uProj; // near, far

float lin(float z) {
    z = z * 2.0 - 1.0;
    return 2.0 * uProj.x * uProj.y / (uProj.y + uProj.x - z * (uProj.y - uProj.x));
}

void main() {
    float d0 = texture(tDepth, vUV).r;
    float z = lin(d0);
    if (z > 140.0) {
        oC = vec4(1);
        return;
    }
    float rad = clamp(.55 * uRes.y / z, 3.0, 60.0);
    float a = ign(gl_FragCoord.xy) * 6.283, o = 0.0;
    for (int i = 0; i < 8; i++) {
        float t = (float(i) + .5) / 8.0, an = a + float(i) * 2.399;
        vec2 of = vec2(cos(an), sin(an)) * rad * sqrt(t) * uRes.zw;
        float z1 = lin(texture(tDepth, vUV + of).r), z2 = lin(texture(tDepth, vUV - of).r);
        float c = (z - z1) + (z - z2); // pairs cancel planar slopes
        o += smoothstep(.02 + z * .002, .30, c) * smoothstep(2.4, .8, max(z - z1, z - z2));
    }
    oC = vec4(mix(1.0 - o / 8.0 * .85, 1.0, smoothstep(90.0, 140.0, z)));
}
