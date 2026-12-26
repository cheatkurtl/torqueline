#include "common.glsl"
layout(location = 0) in vec3 aP;
layout(location = 4) in mat4 iM;
uniform mat4 uLVP;

void main() { gl_Position = uLVP * (iM * vec4(aP, 1.0)); }
