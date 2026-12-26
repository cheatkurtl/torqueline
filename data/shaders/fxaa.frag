in vec2 vUV;
out vec4 oC;
uniform sampler2D tSrc;
uniform vec2 uPx;
uniform float uSharp;

void main() {
    vec4 m = textureLod(tSrc, vUV, 0.0);
    float M = m.a, nw = textureLod(tSrc, vUV + vec2(-1, -1) * uPx * .5, 0.0).a,
          ne = textureLod(tSrc, vUV + vec2(1, -1) * uPx * .5, 0.0).a, sw = textureLod(tSrc, vUV + vec2(-1, 1) * uPx * .5, 0.0).a,
          se = textureLod(tSrc, vUV + vec2(1, 1) * uPx * .5, 0.0).a;
    float lo = min(M, min(min(nw, ne), min(sw, se))), hi = max(M, max(max(nw, ne), max(sw, se)));
    if (hi - lo < max(.045, hi * .11)) {
        vec3 b = (textureLod(tSrc, vUV + vec2(uPx.x, 0), 0.0).rgb + textureLod(tSrc, vUV - vec2(uPx.x, 0), 0.0).rgb +
                  textureLod(tSrc, vUV + vec2(0, uPx.y), 0.0).rgb + textureLod(tSrc, vUV - vec2(0, uPx.y), 0.0).rgb) *
                 .25;
        oC = vec4(clamp(m.rgb + (m.rgb - b) * uSharp, 0.0, 1.0), 1.0);
        return;
    }
    vec2 d = vec2(-((nw + ne) - (sw + se)), (nw + sw) - (ne + se));
    float r = 1.0 / (min(abs(d.x), abs(d.y)) + max((nw + ne + sw + se) * .03125, .0078));
    d = clamp(d * r, -8.0, 8.0) * uPx;
    vec3 A = .5 * (textureLod(tSrc, vUV + d * (1.0 / 3.0 - .5), 0.0).rgb + textureLod(tSrc, vUV + d * (2.0 / 3.0 - .5), 0.0).rgb);
    vec4 B4 = .25 * (textureLod(tSrc, vUV - d * .5, 0.0) + textureLod(tSrc, vUV + d * .5, 0.0));
    vec3 B = A * .5 + B4.rgb;
    float lb = dot(B, vec3(.299, .587, .114));
    oC = vec4(lb < lo || lb > hi ? A : B, 1.0);
}
