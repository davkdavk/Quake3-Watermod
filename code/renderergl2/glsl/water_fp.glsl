#version 460 core

in vec4 var_WorldPos;
in vec3 var_Normal;
in vec2 var_DiffuseTex;

uniform sampler2D u_WaveMap;
uniform sampler2D u_ScreenImageMap;
uniform samplerCube u_CubeMap;
uniform vec4 u_ViewInfo;
uniform vec3 u_ViewOrigin;
uniform vec4 u_WaveOrigin;

out vec4 out_Color;

void main() {
    vec2 waveUV = clamp(var_DiffuseTex, 0.001, 0.999);
    float waveSim = texture(u_WaveMap, waveUV).r;

    vec3 normal = normalize(var_Normal + vec3(waveSim * 0.1, waveSim * 0.1, 0.0));
    vec3 eye = normalize(u_ViewOrigin - var_WorldPos.xyz);

    float aboveWater = clamp(eye.z * 4.0, 0.0, 1.0);
    float NdotV = clamp(dot(eye, normal), 0.0, 1.0);
    float fresnel = pow(1.0 - NdotV, 3.0) * aboveWater * 0.4;

    vec2 screenUV = gl_FragCoord.xy / u_ViewInfo.xy;
    vec2 refractUV = clamp(screenUV + var_Normal.xy * 0.005, 0.02, 0.98);
    vec3 refractColor = texture(u_ScreenImageMap, refractUV).rgb;

    vec3 deep    = vec3(0.01, 0.08, 0.25);
    vec3 shallow = vec3(0.05, 0.35, 0.60);

    vec3 reflectDir = reflect(-eye, normal);
    vec3 reflect = texture(u_CubeMap, reflectDir).rgb;

    float waveCrest = clamp(waveSim * 2.0 + dot(var_Normal, vec3(0.0, 0.0, 1.0)) * 0.5, 0.0, 1.0);
    vec3 color = mix(deep, shallow, waveCrest);

    color = mix(color, reflect, fresnel);
    color = mix(color, refractColor * vec3(0.6, 0.8, 1.0), 0.25);

    float alpha = 0.75 + fresnel * 0.2;
    out_Color = vec4(color, alpha);
}
