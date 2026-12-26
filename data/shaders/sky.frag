#include "common.glsl"
in vec2 vUV;
out vec4 oC;

float fb(vec2 p) {
    float s = 0.0, a = .5;
    for (int i = 0; i < 5; i++) {
        s += a * vn(p);
        p = mat2(1.6, 1.2, -1.2, 1.6) * p + 3.1;
        a *= .5;
    }
    return s;
}

void main() {
    vec4 q = uInvVP * vec4(vUV * 2.0 - 1.0, 1.0, 1.0);
    vec3 d = normalize(q.xyz / q.w - uCam.xyz);
    vec3 c = skyBase(d);
    float s = dot(d, uSun.xyz);
    if (d.y > 0.0) {
        float night = uMisc.x;
        if (night > .01) {
            vec2 g = d.xz / (d.y + .35) * 160.0;
            vec2 i = floor(g);
            float r = h12(i);
            vec2 f = fract(g) - .5 - (vec2(h12(i + 5.0), h12(i + 9.0)) - .5) * .7;
            c += vec3(.8, .9, 1.0) * step(.975, r) * smoothstep(.16, .0, length(f)) * night * (1.0 - smoothstep(.3, .8, uMisc.y)) * (.3 + .7 * fract(r * 91.0)) * .5;
        }
        c += uSunCol.rgb * uSun.w * smoothstep(.99990, .99996, s) * 22.0 * (1.0 - uMisc.y * .9);
        float cov = uMisc.y;
        vec2 cp = d.xz / (d.y + .12) * 1.35 + uWind.xy * uCam.w * .004;
        float n = fb(cp + fb(cp * 1.7) * .35), den = smoothstep(.62 - cov * .42, .86 - cov * .30, n);
        if (den > .002) {
            float l = fb(cp + uSun.xz * .10 + 11.0 * 0.0);
            float lit = sat(.55 + (n - l) * 2.6);
            vec3 cc = mix(mix(uZen.rgb, uHor.rgb, .6) * .85, uSunCol.rgb * uSun.w * .30 + uHor.rgb * .5, lit * (1.0 - cov * .55));
            cc += uSunCol.rgb * uSun.w * pow(max(s, 0.0), 24.0) * .35 * (1.0 - den);
            c = mix(c, cc, den * smoothstep(.0, .22, d.y) * .94);
        }
        float ci = fb(d.xz / (d.y + .2) * vec2(.5, 2.2) + 4.0);
        c += (uSunCol.rgb * uSun.w * .045) * smoothstep(.5, .85, ci) * smoothstep(.05, .4, d.y) * (1.0 - cov);
    }
    oC = vec4(c, 1.0);
}
