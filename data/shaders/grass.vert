#include "common.glsl"
#include "height.glsl"
layout(location = 0) in vec4 aP;
uniform vec4 uTile;
uniform sampler2D tSplat, tRoad;
uniform int uN; // tile origin xz, spacing, max distance ; aP: xyz, blade id
out vec3 vP, vN;
out vec3 vC;
out float vZ;

void main() {
    ivec2 g = ivec2(gl_InstanceID % uN, gl_InstanceID / uN);
    vec2 c = uTile.xy + (vec2(g) + .5) * uTile.z;
    vec2 id = floor(c / uTile.z);
    float r = h12(id), r2 = h12(id + 71.3), r3 = h12(id + 19.7);
    c += (vec2(r, r2) - .5) * uTile.z * 1.5;
    vec2 uv = (c + 4096.0) / 8192.0;
    vec4 sp = textureLod(tSplat, uv, 0.0);
    float edge = textureLod(tRoad, uv, 0.0).g * 12.0;
    float d = distance(c, uCam.xz);
    float dens = (1.0 - sp.r) * (1.0 - sp.b) * (1.0 - .85 * smoothstep(.25, .8, sp.g)) * smoothstep(-.5, -1.3, edge) *
                 (1.0 - .72 * smoothstep(.4, .8, sp.a));
    float k = step(r3, dens) * (1.0 - smoothstep(uTile.w * .72, uTile.w, d + r * uTile.w * .2));
    float h = worldHeight(c);
    if (k <= 0.01 || h < 19.0 || h > uWind.w - 20.0) {
        gl_Position = vec4(2, 2, 2, 1);
        vP = vN = vC = vec3(0);
        vZ = 0.0;
        return;
    }
    float a = r2 * 6.283 + aP.w * 1.7, ca = cos(a), sa = sin(a);
    float tall = mix(.55, 1.25, vn(c * .11)) * (.7 + r * .6);
    vec3 p = aP.xyz * vec3(1.0 + .012 * d, tall * k, 1.0 + .012 * d);
    p.xz = mat2(ca, -sa, sa, ca) * p.xz;
    float bend = aP.y * aP.y * tall;
    float gust = vn(c * .06 - uWind.xy * uCam.w * .9);
    p.xz += uWind.xy * uWind.z * bend * (.35 + 1.1 * gust) * 1.6;
    vec2 away = c - uHeadDir.xz * 0.0 - uCam.xz;
    vP = vec3(c.x, h - .02, c.y) + p;
    vN = normalize(vec3(ca * .35, 1.0, sa * .35));
    float macro = vn(c * .021) * .6 + vn(c * .0063 + 7.0) * .4;
    vec3 base =
        mix(vec3(.050, .072, .018), vec3(.155, .165, .050), aP.y * 1.7) * mix(vec3(.80, .90, .74), vec3(1.35, 1.12, .9), macro);
    vC = base * (.8 + .4 * r3);
    gl_Position = uVP * vec4(vP, 1.0);
    vZ = gl_Position.w;
}
