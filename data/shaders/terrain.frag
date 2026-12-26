#include "common.glsl"
#include "light.glsl"
in vec3 vP;
in float vZ;
out vec4 oC;
uniform sampler2D tNormal, tSplat, tRoad, tRoadInfo;
uniform sampler2DArray tInsetN, tAlb, tNrm;
uniform vec4 uInset[3];
uniform sampler2D tNoise;

float tn(vec2 p) {
    vec2 i = floor(p), f = p - i;
    f = f * f * (3.0 - 2.0 * f);
    return texture(tNoise, (i + f + .5) / 256.0).r;
} // value noise in one fetch

const int GRASS = 0, DIRT = 1, ROCK = 2, SAND = 3, GRAVEL = 4, ASPH = 5, LITTER = 6;
vec3 gA;
vec3 gN;
float gR, gW, gH;

void add(int m, float w, vec2 uv, float far) {
    if (w < .01)
        return;
    float K = float(m);
    vec4 a, n; // near: detail only, middle: both, far: coarse layer only
    if (far > .97) {
        a = texture(tAlb, vec3(uv * .137 + .31, K));
        n = vec4(.5, .5, texture(tNrm, vec3(uv, K)).b, 1);
    } else {
        a = texture(tAlb, vec3(uv, K));
        n = texture(tNrm, vec3(uv, K));
        if (far > .0) {
            a.rgb = mix(a.rgb, texture(tAlb, vec3(uv * .137 + .31, K)).rgb, .25 * min(far * 12.0, 1.0) + .6 * far);
            n.xy = mix(n.xy, vec2(.5), far * .8);
        }
    }
    w *= .25 + a.a * (1.0 - far * .7);
    gA += a.rgb * w;
    gN += vec3(n.xy * 2.0 - 1.0, 0.0) * w;
    gR += n.b * w;
    gW += w;
    gH += a.a * w;
}

void main() {
    vec2 p = vP.xz, uv = (p + 4096.0) / 8192.0;
    vec2 nn = texture(tNormal, uv).xy;
    for (int k = 0; k < 3; k++) {
        vec2 l = p - uInset[k].xy;
        if (l.x > 0.0 && l.y > 0.0 && l.x < 512.0 && l.y < 512.0) {
            float e = min(min(l.x, l.y), min(512.0 - l.x, 512.0 - l.y));
            nn = mix(nn, texture(tInsetN, vec3(l / 512.0, float(k))).xy, sat(e / 12.0));
        }
    }
    vec2 s2 = (nn * 2.0 - 1.0);
    s2 = sign(s2) * s2 * s2 * 2.0;
    vec3 N = normalize(vec3(s2.x, 1.0, s2.y));
    float dist = length(vP - uCam.xyz), far = smoothstep(18.0, 160.0, dist);
    vec4 sp = texture(tSplat, uv);
    vec2 rd = texture(tRoad, uv).rg * 12.0;
    ivec2 it = ivec2(uv * 4096.0);
    vec4 ri = texture(tRoadInfo, uv);
    int type = int(texelFetch(tRoadInfo, it, 0).b * 255.0 / 32.0);
    float lat = rd.x, edge = rd.y, aw = fwidth(edge) + .01;
    float nz = tn(p * .37), nz2 = tn(p * 2.3);
    float rough0 = (nz - .5) * .5 + (nz2 - .5) * .25;
    vec2 ph = ri.xy * 2.0 - 1.0;
    float along = atan(ph.y, ph.x) / (2.0 * PI); // -.5..5 over 12 m
    gA = vec3(0);
    gN = vec3(0);
    gR = 0.0;
    gW = 1e-4;
    gH = 0.0;
    float paved = 0.0, loose = 0.0;
    bool tar = type == 1 || type == 4 || type == 6 || type == 7;
    float road = tar ? smoothstep(-aw, aw, edge + (type == 1 ? rough0 * .12 : 0.0)) : smoothstep(-.55, .35, edge + rough0 * 1.3);
    if (type == 0)
        road = 0.0;
    if (tar)
        paved = road;
    else
        loose = road;
    float nat = 1.0 - road, steep = smoothstep(.80, .66, N.y + (nz - .5) * .1), rock = max(sp.r, steep),
          sand = sp.b * (1.0 - rock), rest = (1.0 - rock) * (1.0 - sand), dirt = sat(sp.g * 1.2 + rough0) * .8,
          snow = smoothstep(uWind.w, uWind.w + 90.0, vP.y + nz * 40.0) * smoothstep(.55, .78, N.y) * nat;
    float shoulder = type == 1 ? smoothstep(-1.6, -.1, edge + rough0) : 0.0;
    float litter = sp.a * smoothstep(.45, .75, sp.a);
    vec2 t = p * .42;
    if (nat > .003) {
        add(GRASS, nat * rest * (1.0 - dirt) * (1.0 - shoulder) * (1.0 - litter), t, far);
        add(DIRT, nat * rest * dirt * (1.0 - shoulder) * (1.0 - litter), t, far);
        add(LITTER, nat * rest * litter * (1.0 - shoulder), t, far);
        add(SAND, nat * sand, t, far);
        add(GRAVEL, nat * rest * shoulder, t * 1.4, far);
        if (rock > .01) {
            vec2 ru = abs(N.x) > abs(N.z) ? vP.zy : vP.xy;
            add(ROCK, nat * rock, mix(p, ru, step(N.y, .72)) * .17, far);
        }
    }
    if (loose > .003)
        add(type == 2 ? GRAVEL : DIRT, loose, t * 1.15, far);
    if (paved > .003)
        add(ASPH, paved, p * .55, far);
    vec3 A = gA / gW;
    vec2 dn = gN.xy / gW;
    float R = gR / gW, H = gH / gW;
    float macro = tn(p * .021) * .6 + tn(p * .0063 + 7.0) * .4;
    A *= mix(vec3(1), mix(vec3(.80, .84, .74), vec3(1.16, 1.10, .96), macro), 1.0 - paved * .75);
    if (type == 2 && loose > 0.0) {
        float rut = exp(-pow((abs(lat) - 1.05) * 2.4, 2.0));
        A *= 1.0 - .20 * rut * loose;
        dn *= 1.0 - .5 * rut;
        A = mix(A, A * vec3(.86, .95, .74), loose * exp(-lat * lat * 5.0) * .7);
    }
    if (type == 3)
        A *= 1.0 - .22 * loose * exp(-lat * lat * 3.0);
    if (type == 5) {
        float lines = tn(vec2(lat * 3.1, along * 12.0 * .35 + floor(p.x * .01)));
        A *= mix(1.0, .72 + .38 * lines, loose);
        dn += vec2(0, (lines - .5) * .25) * loose;
        R = mix(R, .82, loose);
    }
    if (tar) {
        float al = abs(lat), wear = tn(vec2(lat * .9, p.x * .05 + p.y * .05));
        A *= mix(1.0, .82 + .3 * wear, paved);
        if (type == 1) {
            float w = .055, f = fwidth(lat) + .004;
            float side = smoothstep(w + f, w - f * .2, abs(al - 3.95)),
                  mid = smoothstep(w + f, w - f * .2, al) * smoothstep(.17 + .01, .17 - .01, abs(along));
            float paint = max(side, mid) * paved * (.72 + .28 * nz2) * step(.2, H + .2);
            A = mix(A, vec3(.74, .74, .70), paint);
            R = mix(R, .5, paint);
            A *= 1.0 - .12 * exp(-pow((al - 2.0) * 1.7, 2.0)) * paved;
        }
        if (type == 1 || type == 7) {
            float q = abs(tn(p * .42 + nz2 * .25) - .5), fw = fwidth(p.x) + fwidth(p.y),
                  ck = smoothstep(.010 + fw * .3, .003, q) * smoothstep(.56, .68, tn(p * .045 + 3.0)) * paved * (1.0 - far) * .7;
            A *= 1.0 - .55 * ck;
            R = mix(R, .55, ck * .6);
        } // sealed cracks, only in some stretches
        if (type == 4) {
            float f = fwidth(lat) + .004;
            float line = smoothstep(.07 + f, .07 - f * .2, abs(al - 5.9));
            A = mix(A, vec3(.8), line * paved);
            float rub = exp(-pow(lat * .33, 2.0));
            A *= 1.0 - .30 * rub * paved;
            R -= .10 * rub * paved;
        }
        if (type == 6)
            A *= 1.0 - .2 * exp(-lat * lat * .3) * paved;
        if (type == 7) {
            vec2 g = abs(fract(p / 6.0) - .5);
            A = mix(A, vec3(.72), step(.492, max(g.x, g.y)) * .5 * paved);
        }
    }
    if (type == 4) {
        float ka = smoothstep(.12, .3, ri.a) * smoothstep(-aw, aw, edge + 1.15) * (1.0 - paved);
        vec3 kc = fract(along * 4.0) < .5 ? vec3(.62, .035, .03) : vec3(.78);
        A = mix(A, kc, ka);
        R = mix(R, .55, ka);
        dn *= 1.0 - ka;
        float run = smoothstep(-8.6, -9.2, edge) * smoothstep(-11.9, -11.4, edge) * smoothstep(.2, .4, ri.a);
        A = mix(A, texture(tAlb, vec3(t * 1.4, 4.0)).rgb * 1.1, run);
    }
    A = mix(A, vec3(.80, .84, .90) * (.92 + .08 * nz2), snow);
    R = mix(R, .55, snow);
    dn *= 1.0 - snow * .8;
    float wet = uFog.w;
    float pud = wet > .01 ? smoothstep(.62 - wet * .22, .70, tn(p * .23) * .8 + (1.0 - H) * .25 + nz2 * .1) *
                                smoothstep(.985, .998, N.y) * wet * (1.0 - sand)
                          : 0.0;
    A *= 1.0 - .42 * wet * (1.0 - snow);
    R = mix(R, mix(R * .55, .05, pud), wet);
    dn *= 1.0 - pud;
    if (vP.y < 19.2) {
        float w = smoothstep(19.2, 18.2, vP.y);
        A *= 1.0 - .45 * w;
        R = mix(R, .3, w);
    }
    N = normalize(vec3(N.x + dn.x * .75, N.y, N.z + dn.y * .75));
    float ao = mix(1.0, .55 + .45 * smoothstep(.1, .7, H), (1.0 - far)) * (1.0 - .35 * litter * nat);
    vec3 c = shade(A, N, vP, clamp(R, .05, 1.0), 0.0, ao, vZ, 0.0);
    oC = vec4(applyFog(c, vP), 1.0);
}
