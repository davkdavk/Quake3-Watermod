#version 460 core
layout(triangles, equal_spacing, ccw) in;

in vec4 tc_WorldPos[];
in vec4 tc_Color[];

out vec4 var_WorldPos;
out vec4 var_Color;
out vec3 var_Normal;
out vec2 var_DiffuseTex;

uniform mat4 u_ModelViewProjectionMatrix;
uniform float u_Time;
uniform vec4 u_WaveOrigin; // xy min, zw size

const float pi = 3.14159265;

float wave(float amp, float wlen, float spd, vec2 dir, float x, float y) {
    float freq = 2.0 * pi / wlen;
    float phase = spd * freq;
    float theta = dot(dir, vec2(x, y));
    return amp * sin(theta * freq + u_Time * phase);
}

float dWavedx(float amp, float wlen, float spd, vec2 dir, float x, float y) {
    float freq = 2.0 * pi / wlen;
    float phase = spd * freq;
    float theta = dot(dir, vec2(x, y));
    return amp * dir.x * freq * cos(theta * freq + u_Time * phase);
}

float dWavedy(float amp, float wlen, float spd, vec2 dir, float x, float y) {
    float freq = 2.0 * pi / wlen;
    float phase = spd * freq;
    float theta = dot(dir, vec2(x, y));
    return amp * dir.y * freq * cos(theta * freq + u_Time * phase);
}

void main() {
    vec4 pos = gl_TessCoord.x * tc_WorldPos[0] +
               gl_TessCoord.y * tc_WorldPos[1] +
               gl_TessCoord.z * tc_WorldPos[2];

    float x = pos.x;
    float y = pos.y;

    float h = 0.0;
    float dx = 0.0;
    float dy = 0.0;

    h  += wave(5.0,  180.0, 80.0, vec2( 1.0,  0.3), x, y);
    h  += wave(3.75, 120.0, 60.0, vec2(-0.7,  0.7), x, y);
    h  += wave(2.5,   80.0, 40.0, vec2( 0.3, -1.0), x, y);
    h  += wave(1.25,  50.0, 30.0, vec2(-0.5, -0.5), x, y);

    dx += dWavedx(5.0,  180.0, 80.0, vec2( 1.0,  0.3), x, y);
    dx += dWavedx(3.75, 120.0, 60.0, vec2(-0.7,  0.7), x, y);
    dx += dWavedx(2.5,   80.0, 40.0, vec2( 0.3, -1.0), x, y);
    dx += dWavedx(1.25,  50.0, 30.0, vec2(-0.5, -0.5), x, y);

    dy += dWavedy(5.0,  180.0, 80.0, vec2( 1.0,  0.3), x, y);
    dy += dWavedy(3.75, 120.0, 60.0, vec2(-0.7,  0.7), x, y);
    dy += dWavedy(2.5,   80.0, 40.0, vec2( 0.3, -1.0), x, y);
    dy += dWavedy(1.25,  50.0, 30.0, vec2(-0.5, -0.5), x, y);

    vec2 size = vec2(u_WaveOrigin.z, u_WaveOrigin.w);
    vec2 uv = (pos.xy - u_WaveOrigin.xy) / size;
    float edge = min(uv.x, min(1.0 - uv.x, min(uv.y, 1.0 - uv.y)));
    edge = smoothstep(0.0, 0.5, edge * 2.0);

    float waterPlaneZ = pos.z;
    pos.z += h * edge;
    pos.z = clamp(pos.z, waterPlaneZ - 2.0, waterPlaneZ + 6.0);

    vec3 baseNormal = normalize(vec3(-dx, -dy, 1.0));
    var_Normal = normalize(mix(vec3(0.0, 0.0, 1.0), baseNormal, 0.7));

    var_WorldPos = pos;
    var_Color = gl_TessCoord.x * tc_Color[0] +
                gl_TessCoord.y * tc_Color[1] +
                gl_TessCoord.z * tc_Color[2];
    var_DiffuseTex = uv;

    gl_Position = u_ModelViewProjectionMatrix * pos;
}
