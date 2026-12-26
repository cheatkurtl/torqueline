layout(std140) uniform Frame {
    mat4 uVP, uView, uInvVP, uPrevVP, uShadow[3];
    vec4 uCam; // xyz, time
    vec4 uSun; // direction to light, intensity
    vec4 uSunCol, uZen, uHor, uGnd;
    vec4 uFog;            // density, height falloff, base height, wetness
    vec4 uSplit;          // cascade far distances, shadow texel
    vec4 uRes;            // render size, 1/size
    vec4 uHead, uHeadDir; // head light position + power, direction + inner cone
    vec4 uWind;           // xz direction, strength, snow line
    vec4 uMisc;           // night, cloud cover, exposure, rain
    vec4 uCity;           // x: ground height of the town
};

const float PI = 3.14159265;

float sat(float x) { return clamp(x, 0.0, 1.0); }

float h12(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * .1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

float vn(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(h12(i), h12(i + vec2(1, 0)), f.x), mix(h12(i + vec2(0, 1)), h12(i + vec2(1, 1)), f.x), f.y);
}

float ign(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(.06711056, .00583715)))); }

// Cheap analytic sky, shared by background, reflections, ambient and fog so everything agrees.
vec3 skyBase(vec3 d) {
    float up = max(d.y, 0.0), t = 1.0 - pow(1.0 - up, 3.2);
    vec3 c = mix(uHor.rgb, uZen.rgb, t);
    float s = max(dot(d, uSun.xyz), 0.0);
    c += uSunCol.rgb * uSun.w * (.030 * pow(s, 6.0) + .055 * pow(s, 48.0)) * (1.0 - uMisc.y * .75);
    return d.y < 0.0 ? mix(c, uGnd.rgb, sat(-d.y * 5.0)) : c;
}

vec3 applyFog(vec3 c, vec3 wp) {
    vec3 v = wp - uCam.xyz;
    float d = length(v);
    vec3 dir = v / max(d, 1e-3);
    float b = uFog.y, h0 = uCam.y - uFog.z, k = dir.y * b * d;
    float a = uFog.x * exp(-b * max(h0, -20.0)) * d * (abs(k) > 1e-3 ? (1.0 - exp(-k)) / k : 1.0);
    float f = 1.0 - exp(-max(a, 0.0));
    return mix(c, skyBase(normalize(vec3(dir.x, abs(dir.y) * .35 + .02, dir.z))), sat(f));
}
