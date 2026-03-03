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
uniform float u_Time;

out vec4 out_Color;

void main() {
    vec2 waveUV = clamp(var_DiffuseTex, 0.001, 0.999);
    float waveSim = texture(u_WaveMap, waveUV).r;

    vec3 normal = normalize(var_Normal + vec3(waveSim * 0.1, waveSim * 0.1, 0.0));
    vec3 eye = normalize(u_ViewOrigin - var_WorldPos.xyz);

    float NdotV = clamp(dot(eye, normal), 0.0, 1.0);
    float fresnel = pow(1.0 - NdotV, 2.0) * 0.25;

    vec2 screenUV = gl_FragCoord.xy / u_ViewInfo.xy;
    vec2 refractUV = clamp(screenUV + var_Normal.xy * 0.005, 0.02, 0.98);

    float edgeDist = min(var_DiffuseTex.x, min(1.0 - var_DiffuseTex.x, min(var_DiffuseTex.y, 1.0 - var_DiffuseTex.y)));
    float edgeMask = smoothstep(0.0, 0.03, edgeDist);
    refractUV = mix(screenUV, refractUV, edgeMask);
    vec3 refractColor = texture(u_ScreenImageMap, refractUV).rgb;

    vec2 causticUV = var_WorldPos.xy * 0.06 + var_Normal.xy * 0.5;
    float ct = u_Time * 0.6;
    float caustic = sin(causticUV.x + ct) * sin(causticUV.y - ct * 1.3);
    caustic += sin(causticUV.x * 1.7 - ct * 0.8) * sin(causticUV.y * 1.3 + ct * 1.1);
    caustic = caustic * 0.5 + 0.5;
    caustic = smoothstep(0.35, 0.85, caustic);
    caustic *= edgeMask;
    vec3 causticColor = vec3(0.18, 0.42, 0.6) * caustic;

    vec3 deep    = vec3(0.02, 0.10, 0.28);
    vec3 shallow = vec3(0.15, 0.45, 0.75);
    vec3 reflect = vec3(0.65, 0.85, 1.0);

    float waveCrest = clamp(waveSim * 2.0 + dot(var_Normal, vec3(0.0, 0.0, 1.0)) * 0.5, 0.0, 1.0);
    vec3 color = mix(shallow, deep, waveCrest * 0.5);
    color = mix(color, reflect, fresnel);

    float causticStrength = 0.26 * (1.0 - waveCrest);
    vec3 through = refractColor + causticColor;
    color = mix(color, through, causticStrength);

    float alpha = 0.55 + fresnel * 0.15;
    out_Color = vec4(color, alpha);
}
