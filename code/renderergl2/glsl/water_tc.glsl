#version 460 core
layout(vertices = 3) out;

in vec4 var_WorldPos[];
in vec4 var_Color[];

out vec4 tc_WorldPos[];
out vec4 tc_Color[];

uniform vec3 u_ViewOrigin;

void main() {
    tc_WorldPos[gl_InvocationID] = var_WorldPos[gl_InvocationID];
    tc_Color[gl_InvocationID] = var_Color[gl_InvocationID];

    if (gl_InvocationID == 0) {
        gl_TessLevelOuter[0] = 64.0;
        gl_TessLevelOuter[1] = 64.0;
        gl_TessLevelOuter[2] = 64.0;
        gl_TessLevelInner[0] = 64.0;
    }
}
