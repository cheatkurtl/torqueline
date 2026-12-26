#include "common.glsl"
in vec2 vUV;
out vec4 oC;
uniform sampler2D tHdr, tDepth, tAo, tBloom;
uniform vec4 uPost; // motion blur, bloom, rain drops, speed

vec3 aces(vec3 x) {
    x *= .62;
    mat3 a = mat3(.59719, .07600, .02840, .35458, .90834, .13383, .04823, .01566, .83777),
         b = mat3(1.60475, -.10208, -.00327, -.53108, 1.10813, -.07276, -.07367, -.00605, 1.07602);
    x = a * x;
    x = (x * (x + .0245786) - .000090537) / (x * (.983729 * x + .4329510) + .238081);
    return clamp(b * x, 0.0, 1.0);
}

void main() {
    vec2 uv = vUV;
    if (uPost.z > .01) {
        vec2 g = uv * vec2(uRes.x * uRes.w, 1.0) * 14.0;
        g.y += uCam.w * .15;
        vec2 i = floor(g), f = fract(g) - .5;
        float r = h12(i);
        if (r < uPost.z * .30) {
            vec2 o = f - (vec2(h12(i + 3.0), h12(i + 8.0)) - .5) * .5;
            float R = .05 + .13 * fract(r * 37.0) * sat(1.0 - fract(uCam.w * .22 + r * 9.0) * .8);
            float l = length(o);
            if (l < R)
                uv -= o * .035 * (1.0 - l / R) * 4.0;
        }
    }
    float z = texture(tDepth, uv).r;
    vec3 c = texture(tHdr, uv).rgb;
    if (any(isnan(c)))
        c = vec3(0);
    if (uPost.x > .01) {
        vec4 w = uInvVP * vec4(vec3(uv, z) * 2.0 - 1.0, 1.0);
        w /= w.w;
        vec4 q = uPrevVP * w;
        vec2 v = (uv - (q.xy / q.w * .5 + .5)) * uPost.x;
        float l = length(v * vec2(uRes.x * uRes.w, 1.0));
        if (l > .0012 && distance(w.xyz, uCam.xyz) > 3.2) {
            v *= min(1.0, .045 / l);
            float j = ign(gl_FragCoord.xy) - .5;
            float n = 1.0;
            for (int k = 1; k <= 6; k++) {
                vec2 s = uv + v * ((float(k) + j) / 6.0 - .5);
                c += texture(tHdr, s).rgb;
                n += 1.0;
            }
            c /= n;
        }
    }
    float ao = texture(tAo, uv).r;
    c *= mix(1.0, ao, .85);
    c += texture(tBloom, uv).rgb * uPost.y;
    c *= uMisc.z;
    vec2 q = vUV - .5;
    c *= 1.0 - dot(q, q) * .42;
    c = aces(c);
    float l = dot(c, vec3(.2126, .7152, .0722));
    c = mix(vec3(l), c, 1.10);
    c = pow(c, vec3(1.0 / 2.2));
    c += (ign(gl_FragCoord.xy + fract(uCam.w) * 61.0) - .5) / 255.0 * 1.6;
    oC = vec4(c, dot(c, vec3(.299, .587, .114)));
}
