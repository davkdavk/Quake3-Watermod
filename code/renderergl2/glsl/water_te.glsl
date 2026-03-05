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

    vec4 color = gl_TessCoord.x * tc_Color[0] +
                 gl_TessCoord.y * tc_Color[1] +
                 gl_TessCoord.z * tc_Color[2];
    float edge = color.a;

    vec2 size = vec2(u_WaveOrigin.z, u_WaveOrigin.w);
    float tile = max(size.x, size.y) / 512.0;
    tile = max(tile, 1.0);
    vec2 simUV = (pos.xy - u_WaveOrigin.xy) / size;
    simUV = fract(simUV * tile);
    vec2 tileUV = pos.xy / 24.0;
    float ripple = texture(u_RippleMap, clamp(simUV, 0.001, 0.999)).r;

    // Scale the ripple height
    float disp = ripple * u_Params2.x * 80.0 * edge;
    pos.z += disp;
    float waterPlaneZ = pos.z - disp;
    pos.z = clamp(pos.z, waterPlaneZ - 2.0, waterPlaneZ + 6.0);

    vec2 texel = 1.0 / vec2(textureSize(u_RippleMap, 0));
    float rippleX = texture(u_RippleMap, clamp(simUV + vec2(texel.x, 0.0), 0.001, 0.999)).r -
                    texture(u_RippleMap, clamp(simUV - vec2(texel.x, 0.0), 0.001, 0.999)).r;
    float rippleY = texture(u_RippleMap, clamp(simUV + vec2(0.0, texel.y), 0.001, 0.999)).r -
                    texture(u_RippleMap, clamp(simUV - vec2(0.0, texel.y), 0.001, 0.999)).r;

    var_Normal = normalize(vec3(-rippleX * 4.0, -rippleY * 4.0, 1.0));

    var_WorldPos = pos;
    var_Color = color;
    var_DiffuseTex = tileUV;
    var_SimTex = clamp(simUV, 0.001, 0.999);
    var_WaveHeight = ripple;

    gl_Position = u_ModelViewProjectionMatrix * pos;
}
