#include "common.glsl"
#include "light.glsl"
in vec3 vP;
in float vZ;
out vec4 oC;
uniform sampler2D tHeight;

float wv(vec2 p) {
    float t = uCam.w;
    return vn(p * .35 + t * .35) * .5 + vn(p * .9 - t * vec2(.5, .2)) * .28 + vn(p * 2.3 + t * vec2(-.3, .7)) * .14;
}

void main() {
    float dep = 18.0 - texture(tHeight, (vP.xz + 4096.0) / 8192.0).r;
    if (dep < 0.0)
        discard;
    float d = length(vP - uCam.xyz), e = .12, fl = 1.0 / (1.0 + d * .012);
    float h = wv(vP.xz);
    vec3 N = normalize(vec3((h - wv(vP.xz + vec2(e, 0))) * 1.6 * fl, 1.0, (h - wv(vP.xz + vec2(0, e))) * 1.6 * fl));
    vec3 V = normalize(uCam.xyz - vP);
    float F = .02 + .98 * pow(1.0 - max(dot(N, V), 0.0), 5.0);
    vec3 R = reflect(-V, N);
    R.y = abs(R.y);
    vec3 sky = skyBase(R);
    vec3 H = normalize(V + uSun.xyz);
    sky += uSunCol.rgb * uSun.w * min(ggx(max(dot(N, H), 0.0), .06), 60.0) * .25 * shadowAt(vP, N, vZ);
    vec3 body =
        mix(vec3(.05, .09, .07), vec3(.006, .028, .036), sat(dep * .3)) * (uZen.rgb + uHor.rgb + uSunCol.rgb * uSun.w * .3);
    float foam = smoothstep(.35, .0, dep) * (.5 + .5 * vn(vP.xz * 5.0 + uCam.w));
    vec3 c = mix(body, sky, F) + foam * uHor.rgb * .35;
    oC = vec4(applyFog(c, vP), sat(dep * 1.6 + F));
}
