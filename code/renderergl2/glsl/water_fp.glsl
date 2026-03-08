#version 460 core

in vec4 var_WorldPos;
in vec3 var_Normal;
in vec2 var_DiffuseTex;
in vec2 var_SimTex;
in float var_WaveHeight;

uniform sampler2D u_WaveMap;
uniform sampler2D u_ScreenImageMap;
uniform sampler2D u_ScreenDepthMap;
uniform samplerCube u_CubeMap;
uniform vec4 u_ViewInfo;
uniform vec3 u_ViewOrigin;
uniform vec4 u_WaveOrigin;
layout(std140, binding = 0) uniform WaterParams {
    vec4 u_Params0;
    vec4 u_Params1;
    vec4 u_Params2;
    vec4 u_Params3;
};

out vec4 out_Color;

void main() {
    float waveSim = texture(u_WaveMap, var_SimTex).r;

    vec2 rippleUV = var_DiffuseTex * 6.0;
    float ripple = sin(rippleUV.x + waveSim * 6.0) * sin(rippleUV.y - waveSim * 6.0);
    vec3 normal = normalize(var_Normal + vec3(waveSim * 0.1, waveSim * 0.1, 0.0) + vec3(ripple * 0.08, ripple * 0.08, 0.0));
    // Detect if camera is below water surface
    bool underwater = u_ViewOrigin.z < var_WorldPos.z;

    // Flip normal for underwater view
    vec3 surfaceNormal = underwater ? vec3(-var_Normal.x, -var_Normal.y, -var_Normal.z) : var_Normal;

    // Use surfaceNormal everywhere instead of var_Normal
    vec3 eye = normalize(u_ViewOrigin - var_WorldPos.xyz);
    float NdotV = clamp(dot(eye, surfaceNormal), 0.0, 1.0);
    float fresnel = pow(1.0 - NdotV, 5.0) * 0.5;

    vec3 lightDir = normalize(vec3(100.0, 500.0, 100.0));
    vec3 reflectDir = reflect(-lightDir, normal);

    // Use surfaceNormal for specular with tighter highlights
    float spec = pow(max(0.0, dot(surfaceNormal, eye)), 480.0) * 3.0;

    vec2 screenUV = gl_FragCoord.xy / u_ViewInfo.xy;
    float refractStrength = 0.006 + clamp(length(surfaceNormal.xy) * 0.015, 0.0, 0.01);
    vec2 refractUV = underwater
        ? clamp(screenUV - surfaceNormal.xy * refractStrength, 0.02, 0.98)
        : clamp(screenUV + surfaceNormal.xy * refractStrength, 0.02, 0.98);

    float edgeDist = min(var_SimTex.x, min(1.0 - var_SimTex.x, min(var_SimTex.y, 1.0 - var_SimTex.y)));
    float edgeMask = smoothstep(0.0, 0.03, edgeDist);
    refractUV = mix(screenUV, refractUV, edgeMask);
    vec3 refractColor = texture(u_ScreenImageMap, refractUV).rgb;

    vec3 deep    = vec3(0.02, 0.10, 0.28);
    vec3 shallow = vec3(0.15, 0.45, 0.75);
    vec3 reflectTint = vec3(0.65, 0.85, 1.0);
    vec3 cubeDir = reflect(-eye, surfaceNormal);
    vec3 cubeColor = texture(u_CubeMap, cubeDir).rgb;
    float cubeMix = clamp(u_Params3.w, 0.0, 1.0);
    vec3 reflectColor = mix(reflectTint, cubeColor, cubeMix);

    float sceneDepth = texture(u_ScreenDepthMap, screenUV).r;
    float thickness = clamp((sceneDepth - gl_FragCoord.z) * 500.0, 0.0, 1.0);
    vec3 transmission = exp(-vec3(2.2, 1.6, 1.0) * thickness);

    vec2 rippleUV2 = var_DiffuseTex * 4.5;
    float rippleH = 0.0;
    rippleH += sin(rippleUV2.x * 1.6 + u_ViewOrigin.x * 0.02) * 0.5 + 0.5;
    rippleH += sin(rippleUV2.y * 1.9 + u_ViewOrigin.y * 0.02) * 0.5 + 0.5;
    rippleH = clamp(rippleH * 0.5, 0.0, 1.0);

    float waveCrest = clamp(waveSim * 0.8 + abs(var_WaveHeight) * 0.03, 0.0, 1.0);
    float waveGrad = clamp(waveSim * 0.4 + abs(var_WaveHeight) * 0.08, 0.0, 1.0);
    waveGrad = waveGrad * waveGrad * (3.0 - 2.0 * waveGrad);

    vec3 baseColor = mix(deep, shallow, transmission);
    if (u_Params0.y == 1.0) {
        vec3 rippleTint = mix(vec3(0.12, 0.45, 0.72), vec3(0.28, 0.78, 0.9), waveGrad);
        baseColor = mix(baseColor, rippleTint, 0.5);
    } else if (u_Params0.y == 2.0) {
        float crest = smoothstep(0.55, 0.95, waveGrad);
        vec3 crestTint = vec3(0.35, 0.85, 0.95);
        baseColor = mix(baseColor, crestTint, crest * 0.7);
    } else if (u_Params0.y == 3.0) {
        float slope = clamp(length(var_Normal.xy) * 3.0, 0.0, 1.0);
        vec3 slopeTint = mix(vec3(0.10, 0.42, 0.7), vec3(0.25, 0.8, 0.9), slope);
        baseColor = mix(baseColor, slopeTint, 0.6);
    } else {
        baseColor = mix(shallow, deep, waveCrest * 0.2);
    }

    float alpha = mix(0.4, 0.95, thickness) * clamp(u_Params0.x, 0.0, 1.0);
    vec3 finalColor = baseColor + spec;
    finalColor = mix(finalColor, reflectColor, fresnel * (0.6 + rippleH * 0.8));
    finalColor = mix(finalColor, refractColor, 0.12);

    out_Color = vec4(finalColor, alpha);

}
