layout(location = 0) in vec4 aP;
layout(location = 1) in vec4 aC;
layout(location = 2) in vec4 aS;
uniform vec2 uScreen;
out vec2 vUV;
out vec4 vC, vS;

void main() {
    gl_Position = vec4(aP.xy / uScreen * vec2(2, -2) + vec2(-1, 1), 0, 1);
    vUV = aP.zw;
    vC = aC;
    vS = aS;
}
