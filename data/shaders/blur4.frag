in vec2 vUV;
out vec4 oC;
uniform sampler2D tSrc;
uniform vec2 uPx;

void main() {
    vec4 s = vec4(0);
    for (int y = -1; y <= 1; y++)
        for (int x = -1; x <= 1; x++)
            s += texture(tSrc, vUV + vec2(x, y) * uPx * 1.35);
    oC = s / 9.0;
}
