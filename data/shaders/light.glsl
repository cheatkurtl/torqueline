uniform sampler2DArrayShadow tShadow;

float shadowAt(vec3 wp, vec3 n, float viewZ) {
    int c = viewZ < uSplit.x ? 0 : viewZ < uSplit.y ? 1 : 2;
    if (viewZ > uSplit.z)
        return 1.0;
    float bias = c == 0 ? .02 : c == 1 ? .06 : .25;
    vec4 p = uShadow[c] * vec4(wp + n * bias, 1.0);
    vec3 q = p.xyz * .5 + .5;
    if (q.z > 1.0)
        return 1.0;
    float a = ign(gl_FragCoord.xy) * 6.283, r = uSplit.w * 1.4;
    vec2 u = vec2(cos(a), sin(a)) * r, v = vec2(-u.y, u.x);
    float s = 0.0;
    s += texture(tShadow, vec4(q.xy + u, c, q.z));
    s += texture(tShadow, vec4(q.xy - u, c, q.z));
    s += texture(tShadow, vec4(q.xy + v, c, q.z));
    s += texture(tShadow, vec4(q.xy - v, c, q.z));
    s *= .25;
    return mix(s, 1.0, smoothstep(uSplit.z * .85, uSplit.z, viewZ));
}

float ggx(float nh, float a) {
    float a2 = a * a, d = nh * nh * (a2 - 1.0) + 1.0;
    return a2 / (PI * d * d);
}

vec3 shade(vec3 alb, vec3 N, vec3 wp, float rough, float metal, float ao, float viewZ, float trans) {
    vec3 V = normalize(uCam.xyz - wp), L = uSun.xyz;
    float nv = max(dot(N, V), .04), ndl = dot(N, L), sh = shadowAt(wp, N, viewZ);
    vec3 F0 = mix(vec3(.04), alb, metal), H = normalize(V + L + vec3(1e-4, 2e-4, 0));
    float a = max(rough * rough, .025);
    float nl = max(ndl, 0.0), k = a * .5, vis = .25 / ((nl * (1.0 - k) + k) * (nv * (1.0 - k) + k));
    vec3 F = F0 + (1.0 - F0) * pow(1.0 - max(dot(V, H), 0.0), 5.0);
    vec3 dif = alb * (1.0 - metal);
    vec3 sun = uSunCol.rgb * uSun.w * sh;
    vec3 c = sun * nl * (dif / PI + F * min(ggx(max(dot(N, H), 0.0), a) * vis, 24.0));
    c += sun * dif * trans * (.35 * max(-ndl, 0.0) + .55 * pow(max(dot(-V, L), 0.0), 4.0)) / PI;
    vec3 amb = mix(uGnd.rgb * .9 + uHor.rgb * .12, mix(uHor.rgb, uZen.rgb, .55), N.y * .5 + .5);
    c += dif * amb * ao;
    if (rough < .84 && trans == 0.0) {
        vec3 R = reflect(-V, N);
        vec3 env = mix(skyBase(normalize(R + N * a)), amb, rough * .8);
        vec3 Fe = F0 + (max(vec3(1.0 - rough), F0) - F0) * pow(1.0 - nv, 5.0);
        c += env * Fe * ao * sat(1.0 + R.y * 1.2);
    } else
        c += amb * .045 * ao;
    if (uHead.w > 0.0) {
        vec3 l = uHead.xyz - wp;
        float d = max(length(l), .01);
        l /= d;
        float cone = smoothstep(uHeadDir.w - .22, uHeadDir.w + .05, dot(-l, uHeadDir.xyz));
        vec3 h2 = normalize(l + V + vec3(1e-4));
        c += vec3(1.0, .93, .8) * uHead.w * 2.2 * (cone + .06) / (1.0 + d * d * .006) * max(dot(N, l), 0.0) *
             (dif / PI + F0 * min(ggx(max(dot(N, h2), 0.0), a), 6.0) * .25);
    }
    return c;
}
