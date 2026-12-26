uniform sampler2D tHeight;
uniform sampler2DArray tInset;
uniform vec4 uInset[3];

// Cubic B-spline from four bilinear taps - identical to World::height() on the CPU, so tyres sit exactly on the rendered ground.
vec4 bsW(float t) {
    float i = 1.0 - t;
    vec4 w;
    w.x = i * i * i / 6.0;
    w.y = (3.0 * t * t * t - 6.0 * t * t + 4.0) / 6.0;
    w.w = t * t * t / 6.0;
    w.z = 1.0 - w.x - w.y - w.w;
    return w;
}

float worldHeight(vec2 p) {
    vec2 uv = (p + 4096.0) / 2.0 - .5, i = floor(uv), f = uv - i;
    vec4 x = bsW(f.x), y = bsW(f.y);
    vec2 g0 = vec2(x.x + x.y, y.x + y.y), g1 = 1.0 - g0;
    vec2 a = (i + vec2(x.y / g0.x, y.y / g0.y) - .5) / 4096.0, b = (i + vec2(x.w / g1.x, y.w / g1.y) + 1.5) / 4096.0;
    float h = g0.y * (g0.x * textureLod(tHeight, a, 0.0).r + g1.x * textureLod(tHeight, vec2(b.x, a.y), 0.0).r) +
              g1.y * (g0.x * textureLod(tHeight, vec2(a.x, b.y), 0.0).r + g1.x * textureLod(tHeight, b, 0.0).r);
    for (int k = 0; k < 3; k++) {
        vec2 l = p - uInset[k].xy;
        if (l.x > 0.0 && l.y > 0.0 && l.x < 512.0 && l.y < 512.0) {
            float e = min(min(l.x, l.y), min(512.0 - l.x, 512.0 - l.y));
            uv = l * 2.0 - .5;
            i = floor(uv);
            f = uv - i;
            x = bsW(f.x);
            y = bsW(f.y);
            g0 = vec2(x.x + x.y, y.x + y.y);
            g1 = 1.0 - g0;
            a = (i + vec2(x.y / g0.x, y.y / g0.y) - .5) / 1024.0;
            b = (i + vec2(x.w / g1.x, y.w / g1.y) + 1.5) / 1024.0;
            float K = float(k);
            float q =
                g0.y * (g0.x * textureLod(tInset, vec3(a, K), 0.0).r + g1.x * textureLod(tInset, vec3(b.x, a.y, K), 0.0).r) +
                g1.y * (g0.x * textureLod(tInset, vec3(a.x, b.y, K), 0.0).r + g1.x * textureLod(tInset, vec3(b, K), 0.0).r);
            return mix(h, q, sat(e / 12.0));
        }
    }
    return h;
}
