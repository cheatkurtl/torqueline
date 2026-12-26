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

// Street lights of Sundhafen. They stand on a fixed grid (see world.cpp), so the position is folded into one quarter of a block
// and four lamps cover every point of the town.
vec3 streetLight(vec3 wp, vec3 N, vec3 V, vec3 dif, vec3 F0, float a, float base) {
    vec2 q = wp.xz - vec2(-330.0, -2760.0);
    if (uMisc.x < .02 || abs(q.x) > 462.0 || abs(q.y) > 324.0)
        return vec3(0);
    vec2 e = q + vec2(460.0, 322.0), s, l = mod(e, 92.0) - 46.0;
    s = vec2(l.x < 0.0 ? -1.0 : 1.0, l.y < 0.0 ? -1.0 : 1.0);
    vec3 p = vec3(abs(l.x), wp.y - base, abs(l.y)), n = vec3(N.x * s.x, N.y, N.z * s.y), v = vec3(V.x * s.x, V.y, V.z * s.y);
    vec3 c = vec3(0);
    for (int i = 0; i < 4; i++) {
        float o = i < 2 ? 42.95 : 49.05;
        vec3 d = ((i & 1) == 0 ? vec3(20.875, 6.95, o) : vec3(o, 6.95, 20.875)) - p;
        float r = length(d);
        d /= r;
        float cone = smoothstep(.15, .75, d.y), nd = max(dot(n, d), 0.0);
        vec3 h = normalize(d + v + vec3(1e-4));
        c += cone * nd / (1.0 + r * r * .05) * (dif / PI + F0 * min(ggx(max(dot(n, h), 0.0), a), 10.0) * .25);
    }
    return c * vec3(1.0, .74, .42) * 3.2 * uMisc.x;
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
    c += streetLight(wp, N, V, dif, F0, a, uCity.x);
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
