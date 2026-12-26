in vec2 vUV;
out vec4 oC;
uniform sampler2D tSrc;
uniform vec2 uPx;
uniform float uFirst;

vec3 S(vec2 o) {
    vec3 c = texture(tSrc, vUV + o * uPx).rgb;
    if (any(isnan(c)) || any(isinf(c)))
        c = vec3(0);
    return uFirst > .5 ? min(c, vec3(40.0)) / (1.0 + max(c.r, max(c.g, c.b))) : c;
}

void main() {
    vec3 c = S(vec2(-1)) + S(vec2(1, -1)) + S(vec2(-1, 1)) + S(vec2(1));
    c = c * .125 + (S(vec2(-2, 0)) + S(vec2(2, 0)) + S(vec2(0, -2)) + S(vec2(0, 2))) * .0625 + S(vec2(0)) * .25;
    if (uFirst > .5) {
        c = c / max(1.0 - max(c.r, max(c.g, c.b)), .03);
    }
    oC = vec4(c, 1.0);
}
