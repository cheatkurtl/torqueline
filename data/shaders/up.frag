in vec2 vUV;
out vec4 oC;
uniform sampler2D tSrc;
uniform vec2 uPx;

void main() {
    vec3 c = texture(tSrc, vUV).rgb * 4.0;
    c += (texture(tSrc, vUV + vec2(1, 0) * uPx).rgb + texture(tSrc, vUV - vec2(1, 0) * uPx).rgb +
          texture(tSrc, vUV + vec2(0, 1) * uPx).rgb + texture(tSrc, vUV - vec2(0, 1) * uPx).rgb) *
         2.0;
    c += texture(tSrc, vUV + uPx).rgb + texture(tSrc, vUV - uPx).rgb + texture(tSrc, vUV + vec2(1, -1) * uPx).rgb +
         texture(tSrc, vUV + vec2(-1, 1) * uPx).rgb;
    oC = vec4(c / 16.0, 1.0);
}
