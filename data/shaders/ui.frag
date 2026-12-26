in vec2 vUV;
in vec4 vC, vS;
out vec4 oC;
uniform sampler2D tFont, tMap; // vS: mode, half w, half h, radius / weight

void main() {
    int m = int(vS.x + .5);
    float a = 1.0;
    vec3 c = vC.rgb;
    if (m == 1) {
        float d = texture(tFont, vUV).r, w = fwidth(d) * .75;
        a = smoothstep(.5 - vS.w - w, .5 - vS.w + w, d);
    } else if (m == 2) {
        vec2 q = abs(vUV) - vS.yz + vS.w;
        float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - vS.w;
        a = 1.0 - smoothstep(-.7, .7, d);
    } else if (m == 3) {
        vec2 q = vUV * 2.0 - 1.0;
        if (dot(vS.yz, vS.yz) > 0.0)
            q = (gl_FragCoord.xy - vS.yz) / vS.w;
        c *= texture(tMap, vUV).rgb;
    } else if (m == 4) {
        float l = length(vUV);
        a = (1.0 - smoothstep(vS.y - .8, vS.y + .8, l)) * smoothstep(vS.z - .8, vS.z + .8, l);
    }
    oC = vec4(c, vC.a * a);
}
