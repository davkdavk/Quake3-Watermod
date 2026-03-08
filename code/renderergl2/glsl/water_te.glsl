#version 460 core
layout(triangles, fractional_odd_spacing, ccw) in;

in vec4 tc_WorldPos[];
in vec4 tc_Color[];

out vec4 var_WorldPos;
out vec4 var_Color;
out vec3 var_Normal;
out vec2 var_DiffuseTex;
out vec2 var_SimTex;
out float var_WaveHeight;

uniform mat4 u_ModelViewProjectionMatrix;
uniform vec3 u_ViewOrigin;
uniform float u_Time;
uniform vec4 u_WaveOrigin; // xy min, zw size

uniform sampler2D u_RippleMap;

layout(std140, binding = 0) uniform WaterParams {
    vec4 u_Params0;
    vec4 u_Params1;
    vec4 u_Params2;
    vec4 u_Params3;
};

void main() {
    vec4 pos = gl_TessCoord.x * tc_WorldPos[0] +
               gl_TessCoord.y * tc_WorldPos[1] +
               gl_TessCoord.z * tc_WorldPos[2];

    pos.z -= 10.0;

    vec4 color = gl_TessCoord.x * tc_Color[0] +
                 gl_TessCoord.y * tc_Color[1] +
                 gl_TessCoord.z * tc_Color[2];
    vec2 size = vec2(u_WaveOrigin.z, u_WaveOrigin.w);
    vec2 simUV = (pos.xy - u_WaveOrigin.xy) / size;
    float edgeDist = min(simUV.x, min(1.0 - simUV.x, min(simUV.y, 1.0 - simUV.y)));
    float edge = smoothstep(0.0, 0.03, edgeDist);
    float ripple = texture(u_RippleMap, clamp(simUV, 0.001, 0.999)).r;

    // Low-frequency swell (ocean-like motion)
    vec2 dir1 = normalize(vec2(0.8, 0.6));
    vec2 dir2 = normalize(vec2(-0.4, 0.9));
    float phase1 = dot(pos.xy, dir1) * 0.004 + u_Time * 0.25;
    float phase2 = dot(pos.xy, dir2) * 0.006 + u_Time * 0.18;
    float swell = (sin(phase1) * 0.65 + sin(phase2) * 0.35) * edge;
    vec2 swellGrad = (dir1 * 0.004 * cos(phase1) * 0.65 +
                     dir2 * 0.006 * cos(phase2) * 0.35) * edge;

    // Scale the ripple height
    float baseZ = pos.z;  // original water plane Z before displacement
    float disp = ripple * u_Params2.x * 8.0 * edge;
    disp += swell * 6.0;
    pos.z = baseZ + disp;

    vec2 texel = 1.0 / vec2(textureSize(u_RippleMap, 0));
    float rippleX = texture(u_RippleMap, clamp(simUV + vec2(texel.x, 0.0), 0.001, 0.999)).r -
                    texture(u_RippleMap, clamp(simUV - vec2(texel.x, 0.0), 0.001, 0.999)).r;
    float rippleY = texture(u_RippleMap, clamp(simUV + vec2(0.0, texel.y), 0.001, 0.999)).r -
                    texture(u_RippleMap, clamp(simUV - vec2(0.0, texel.y), 0.001, 0.999)).r;

    var_Normal = normalize(vec3(-(rippleX * 1.5 + swellGrad.x * 50.0),
                                -(rippleY * 1.5 + swellGrad.y * 50.0),
                                1.0));

    var_WorldPos = pos;
    var_Color = color;
    var_DiffuseTex = pos.xy / 12.0;
    var_SimTex = clamp(simUV, 0.001, 0.999);
    var_WaveHeight = ripple;

    gl_Position = u_ModelViewProjectionMatrix * pos;
}
